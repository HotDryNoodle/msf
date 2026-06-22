#include "track.h"
#include <opencv2/core.hpp>
#include <algorithm>

Track::Track(KAL_MEAN& mean, KAL_COVA& covariance, int track_id, int label_index, int n_init,
	int max_age, const FEATURE& feature, float ema_alpha)
{
	this->mean = mean;
	this->covariance = covariance;
	this->track_id = track_id;
	this->class_label = label_index;
	this->hits = 1;
	this->age = 1;
	this->time_since_update = 0;
	this->state = TrackState::Tentative;
	this->ema_alpha_ = ema_alpha;
	
	// Normalize initial feature
	FEATURE normalized_feat = feature;
	float norm = normalized_feat.norm();
	if (norm > 1e-12f) {
		normalized_feat /= norm;
	}
	
	features = FEATURESS(1, k_feature_dim);
	features.row(0) = normalized_feat;

	this->_n_init = n_init;
	this->_max_age = max_age;
}

void Track::predit(KalmanFilter* kf)
{
	/*Propagate the state distribution to the current time step using a
		Kalman filter prediction step.

		Parameters
		----------
		kf : kalman_filter.KalmanFilter
			The Kalman filter.
		*/

	// Pass time_since_update to allow dynamic process noise adjustment
	kf->predict(this->mean, this->covariance, this->time_since_update);
	this->age += 1;
	this->time_since_update += 1;
}

void Track::update(KalmanFilter* const kf, const DETECTION_ROW& detection)
{
	// Pass detection confidence to Kalman update for NSA Kalman algorithm
	// High confidence -> lower measurement noise -> more trust in detection
	KAL_DATA pa = kf->update(this->mean, this->covariance, detection.to_xyah(), detection.confidence);
	this->mean = pa.first;
	this->covariance = pa.second;

	// 1. L2 normalize new feature
	FEATURE normalized_feat = detection.feature;
	float norm = normalized_feat.norm();
	if (norm > 1e-12f) {
		normalized_feat /= norm;
	}

	// 2. EMA smoothing: only keep one smoothed feature (like Python implementation)
	if (features.rows() > 0) {
		FEATURE last_feat = features.row(features.rows() - 1);
		FEATURE smooth_feat = ema_alpha_ * last_feat + (1.0f - ema_alpha_) * normalized_feat;
		float smooth_norm = smooth_feat.norm();
		if (smooth_norm > 1e-12f) {
			smooth_feat /= smooth_norm;
		}
		// Replace with single smoothed feature
		features = FEATURESS(1, k_feature_dim);
		features.row(0) = smooth_feat;
	} else {
		// First feature
		features = FEATURESS(1, k_feature_dim);
		features.row(0) = normalized_feat;
	}

	this->hits += 1;
	this->time_since_update = 0;
	if (this->state == TrackState::Tentative && this->hits >= this->_n_init) {
		this->state = TrackState::Confirmed;
	}
}

void Track::mark_missed()
{
	if (this->state == TrackState::Tentative) {
		this->state = TrackState::Deleted;
	} else if (this->time_since_update > this->_max_age) {
		this->state = TrackState::Deleted;
	}
}

bool Track::is_confirmed() { return this->state == TrackState::Confirmed; }

bool Track::is_deleted() { return this->state == TrackState::Deleted; }

bool Track::is_tentative() { return this->state == TrackState::Tentative; }

DETECTBOX Track::to_tlwh()
{
	DETECTBOX ret = mean.leftCols(4);
	ret(2) *= ret(3);  // aspect_ratio * height = width
	ret.leftCols(2) -= (ret.rightCols(2) / 2);  // center - size/2 = top-left
	
	// Handle invalid bbox (negative width/height) caused by prediction drift
	// This is a temporary fix - the root cause is prediction position drift
	if (ret(2) < 0 || ret(3) < 0) {
		// If bbox is invalid, clamp to small positive values
		// This prevents IOU calculation errors but indicates prediction drift
		ret(2) = std::max(ret(2), 1.0f);
		ret(3) = std::max(ret(3), 1.0f);
	}
	
	return ret;
}

void Track::camera_update(const cv::Mat& warp_matrix)
{
	// Follow boxmot StrongSORT behavior:
	// 1) Get current bbox in tlbr
	// 2) Apply warp to (x1,y1) and (x2,y2)
	// 3) Convert back to xyah and overwrite mean[:4]
	if (warp_matrix.empty()) return;

	// Only support 2x3 (affine) or 3x3 (homography). Otherwise ignore.
	if (!((warp_matrix.rows == 2 && warp_matrix.cols == 3) ||
	      (warp_matrix.rows == 3 && warp_matrix.cols == 3))) {
		return;
	}

	const DETECTBOX tlwh = this->to_tlwh();
	const float x1 = tlwh[0];
	const float y1 = tlwh[1];
	const float x2 = tlwh[0] + tlwh[2];
	const float y2 = tlwh[1] + tlwh[3];

	cv::Mat H;
	if (warp_matrix.rows == 2) {
		// Convert 2x3 to 3x3
		H = cv::Mat::eye(3, 3, CV_32F);
		warp_matrix.convertTo(H(cv::Rect(0, 0, 3, 2)), CV_32F);
	} else {
		warp_matrix.convertTo(H, CV_32F);
	}

	auto warp_point = [&](float px, float py) -> std::pair<float, float> {
		const float w0 = H.at<float>(0, 0) * px + H.at<float>(0, 1) * py + H.at<float>(0, 2);
		const float w1 = H.at<float>(1, 0) * px + H.at<float>(1, 1) * py + H.at<float>(1, 2);
		const float w2 = H.at<float>(2, 0) * px + H.at<float>(2, 1) * py + H.at<float>(2, 2);
		if (std::abs(w2) < 1e-6f) return {w0, w1};
		return {w0 / w2, w1 / w2};
	};

	const auto p1 = warp_point(x1, y1);
	const auto p2 = warp_point(x2, y2);

	const float nw = p2.first - p1.first;
	const float nh = p2.second - p1.second;

	// Guard against invalid results
	const float safe_w = std::max(nw, 1.0f);
	const float safe_h = std::max(nh, 1.0f);

	const float cx = p1.first + safe_w * 0.5f;
	const float cy = p1.second + safe_h * 0.5f;
	const float a = safe_w / safe_h;

	// Overwrite state (xyah)
	this->mean(0) = cx;
	this->mean(1) = cy;
	this->mean(2) = a;
	this->mean(3) = safe_h;
}

void Track::featuresAppendOne(const FEATURE& f)
{
	int size = this->features.rows();
	FEATURESS newfeatures = FEATURESS(size + 1, k_feature_dim);
	newfeatures.block(0, 0, size, k_feature_dim) = this->features;
	newfeatures.row(size) = f;
	features = newfeatures;
}

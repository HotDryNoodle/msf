#include "tracker.h"
#include "linear_assignment.h"
#include "model.h"
#include "nn_matching.h"
#include <opencv2/core.hpp>
using namespace std;

//#define MY_inner_DEBUG
#ifdef MY_inner_DEBUG
#include <iostream>
#include <string>
#endif

tracker::tracker(/*NearNeighborDisMetric *metric,*/
	float max_cosine_distance, int nn_budget, float max_iou_distance, int max_age, int n_init, float ema_alpha, float mc_lambda)
{
	this->metric = new NearNeighborDisMetric(
		NearNeighborDisMetric::METRIC_TYPE::cosine, max_cosine_distance, nn_budget);
	this->max_iou_distance = max_iou_distance;
	this->max_age = max_age;
	this->n_init = n_init;
	this->ema_alpha = ema_alpha;
	this->mc_lambda = mc_lambda;

	this->kf = new KalmanFilter();
	this->tracks.clear();
	this->_next_idx = 1;
}

void tracker::camera_update(const cv::Mat& warp_matrix)
{
	if (warp_matrix.empty()) return;
	for (Track& t : tracks) {
		t.camera_update(warp_matrix);
	}
}

void tracker::predict()
{
	// Debug: print prediction info for first few tracks
	int debug_count = 0;
	for (Track& track : tracks) {
		if (debug_count < 3) {
			DETECTBOX before = track.to_tlwh();
			track.predit(kf);
			DETECTBOX after = track.to_tlwh();
			printf("[DEBUG] Track[%d] predict: before=[%.1f,%.1f,%.1f,%.1f], after=[%.1f,%.1f,%.1f,%.1f], tsu=%d\n",
			       track.track_id, before[0], before[1], before[2], before[3],
			       after[0], after[1], after[2], after[3], track.time_since_update);
			debug_count++;
		} else {
			track.predit(kf);
		}
	}
}

void tracker::update(const DETECTIONS& detections)
{
	// Debug: print track states before matching
	int confirmed_before = 0;
	int tentative_before = 0;
	int time_since_update_0 = 0, time_since_update_1 = 0, time_since_update_2plus = 0;
	for (Track& t : tracks) {
		if (t.is_confirmed()) confirmed_before++;
		if (t.is_tentative()) tentative_before++;
		if (t.time_since_update == 0) time_since_update_0++;
		else if (t.time_since_update == 1) time_since_update_1++;
		else time_since_update_2plus++;
	}
	printf("[DEBUG] Before matching: detections=%zu, confirmed=%d, tentative=%d, tsu=0:%d, tsu=1:%d, tsu>=2:%d\n",
	       detections.size(), confirmed_before, tentative_before, 
	       time_since_update_0, time_since_update_1, time_since_update_2plus);
	
	TRACHER_MATCHD res;
	_match(detections, res);

	vector<MATCH_DATA>& matches = res.matches;
	//#ifdef MY_inner_DEBUG
	//    printf("res.matches size = %d:\n", matches.size());
	//#endif
	for (MATCH_DATA& data : matches) {
		int track_idx = data.first;
		int detection_idx = data.second;
		//#ifdef MY_inner_DEBUG
		//        printf("\t%d == %d;\n", track_idx, detection_idx);
		//#endif
		tracks[track_idx].update(this->kf, detections[detection_idx]);
	}
	vector<int>& unmatched_tracks = res.unmatched_tracks;
	//#ifdef MY_inner_DEBUG
	//    printf("res.unmatched_tracks size = %d\n", unmatched_tracks.size());
	//#endif
	if (unmatched_tracks.size() > 0) {
		int tentative_missed = 0, confirmed_missed = 0;
		for (int& track_idx : unmatched_tracks) {
			bool was_tentative = tracks[track_idx].is_tentative();
			this->tracks[track_idx].mark_missed();
			if (was_tentative) tentative_missed++;
			else confirmed_missed++;
		}
		printf("[DEBUG] Marked missed: tentative=%d, confirmed=%d, total=%zu\n",
		       tentative_missed, confirmed_missed, unmatched_tracks.size());
	}
	vector<int>& unmatched_detections = res.unmatched_detections;
	//#ifdef MY_inner_DEBUG
	//    printf("res.unmatched_detections size = %d\n", unmatched_detections.size());
	//#endif
	printf("[DEBUG] Creating %zu new tracks from unmatched detections\n", unmatched_detections.size());
	for (int& detection_idx : unmatched_detections) {
		this->_initiate_track(detections[detection_idx]);
	}
	//#ifdef MY_inner_DEBUG
	//    int size = tracks.size();
	//    printf("now track size = %d\n", size);
	//#endif
	int deleted_count = 0;
	vector<Track>::iterator it;
	for (it = tracks.begin(); it != tracks.end();) {
		if ((*it).is_deleted()) {
			deleted_count++;
			it = tracks.erase(it);
		} else {
			++it;
		}
	}
	if (deleted_count > 0) {
		printf("[DEBUG] Deleted %d tracks, remaining=%zu\n", deleted_count, tracks.size());
	}

	vector<int> active_targets;
	vector<TRACKER_DATA> tid_features;
	int confirmed_count = 0;
	int tentative_count = 0;
	deleted_count = 0;
	for (Track& track : tracks) {
		if (track.is_confirmed()) {
			confirmed_count++;
			active_targets.push_back(track.track_id);
			tid_features.push_back(std::make_pair(track.track_id, track.features));
			FEATURESS t = FEATURESS(0, k_feature_dim);
			track.features = t;
		} else if (track.is_tentative()) {
			tentative_count++;
		} else if (track.is_deleted()) {
			deleted_count++;
		}
	}
	printf("[DEBUG] Track states: confirmed=%d, tentative=%d, deleted=%d, total=%zu\n",
	       confirmed_count, tentative_count, deleted_count, tracks.size());
	this->metric->partial_fit(tid_features, active_targets);
}

void tracker::_match(const DETECTIONS& detections, TRACHER_MATCHD& res)
{
	vector<int> confirmed_tracks;
	vector<int> unconfirmed_tracks;
	int idx = 0;
	for (Track& t : tracks) {
		if (t.is_confirmed())
			confirmed_tracks.push_back(idx);
		else
			unconfirmed_tracks.push_back(idx);
		idx++;
	}

	printf("[DEBUG] _match: detections=%zu, confirmed_tracks=%zu, unconfirmed_tracks=%zu, total_tracks=%zu\n",
	       detections.size(), confirmed_tracks.size(), unconfirmed_tracks.size(), tracks.size());
	printf("[DEBUG] matching_threshold=%.3f, max_iou_distance=%.3f, mc_lambda=%.3f, n_init=%d\n",
	       this->metric->mating_threshold, this->max_iou_distance, this->mc_lambda, this->n_init);
	
	// Debug: print track hits distribution
	if (tracks.size() > 0) {
		int hits_1 = 0, hits_2 = 0, hits_3plus = 0;
		for (const Track& t : tracks) {
			if (t.hits == 1) hits_1++;
			else if (t.hits == 2) hits_2++;
			else if (t.hits >= 3) hits_3plus++;
		}
		printf("[DEBUG] Track hits distribution: hits=1:%d, hits=2:%d, hits>=3:%d\n",
		       hits_1, hits_2, hits_3plus);
	}

	TRACHER_MATCHD matcha = linear_assignment::getInstance()->matching_cascade(this,
		&tracker::gated_matric, this->metric->mating_threshold, this->max_age, this->tracks,
		detections, confirmed_tracks);
	printf("[DEBUG] Cascade matching: matches=%zu, unmatched_tracks=%zu, unmatched_detections=%zu\n",
	       matcha.matches.size(), matcha.unmatched_tracks.size(), matcha.unmatched_detections.size());
	
	vector<int> iou_track_candidates;
	iou_track_candidates.assign(unconfirmed_tracks.begin(), unconfirmed_tracks.end());
	vector<int>::iterator it;
	for (it = matcha.unmatched_tracks.begin(); it != matcha.unmatched_tracks.end();) {
		int idx = *it;
		if (tracks[idx].time_since_update == 1) { // push into unconfirmed
			iou_track_candidates.push_back(idx);
			it = matcha.unmatched_tracks.erase(it);
			continue;
		}
		++it;
	}
	printf("[DEBUG] IOU matching candidates: %zu (unconfirmed=%zu, time_since_update=1=%zu)\n",
	       iou_track_candidates.size(), unconfirmed_tracks.size(), 
	       iou_track_candidates.size() - unconfirmed_tracks.size());
	
	TRACHER_MATCHD matchb = linear_assignment::getInstance()->min_cost_matching(this,
		&tracker::iou_cost, this->max_iou_distance, this->tracks, detections, iou_track_candidates,
		matcha.unmatched_detections);
	printf("[DEBUG] IOU matching: matches=%zu, unmatched_tracks=%zu, unmatched_detections=%zu\n",
	       matchb.matches.size(), matchb.unmatched_tracks.size(), matchb.unmatched_detections.size());
	
	// get result:
	res.matches.assign(matcha.matches.begin(), matcha.matches.end());
	res.matches.insert(res.matches.end(), matchb.matches.begin(), matchb.matches.end());
	// unmatched_tracks;
	res.unmatched_tracks.assign(matcha.unmatched_tracks.begin(), matcha.unmatched_tracks.end());
	res.unmatched_tracks.insert(
		res.unmatched_tracks.end(), matchb.unmatched_tracks.begin(), matchb.unmatched_tracks.end());
	res.unmatched_detections.assign(
		matchb.unmatched_detections.begin(), matchb.unmatched_detections.end());
	
	printf("[DEBUG] Final: total_matches=%zu, total_unmatched_tracks=%zu, total_unmatched_detections=%zu\n",
	       res.matches.size(), res.unmatched_tracks.size(), res.unmatched_detections.size());
}

void tracker::_initiate_track(const DETECTION_ROW& detection)
{
	KAL_DATA data = kf->initiate(detection.to_xyah());
	KAL_MEAN mean = data.first;
	KAL_COVA covariance = data.second;

	this->tracks.push_back(Track(mean, covariance, this->_next_idx, detection.class_label,
		this->n_init, this->max_age, detection.feature, this->ema_alpha));
	_next_idx += 1;
}

DYNAMICM tracker::gated_matric(std::vector<Track>& tracks, const DETECTIONS& dets,
	const std::vector<int>& track_indices, const std::vector<int>& detection_indices)
{
	FEATURESS features(detection_indices.size(), k_feature_dim);
	int pos = 0;
	for (int i : detection_indices) {
		features.row(pos++) = dets[i].feature;
	}
	vector<int> targets;
	for (int i : track_indices) {
		targets.push_back(tracks[i].track_id);
	}
	DYNAMICM cost_matrix = this->metric->distance(features, targets);
	
	// Debug: print feature distance statistics
	if (cost_matrix.rows() > 0 && cost_matrix.cols() > 0) {
		float min_dist = cost_matrix.minCoeff();
		float max_dist = cost_matrix.maxCoeff();
		float mean_dist = cost_matrix.mean();
		printf("[DEBUG] Feature distance: min=%.3f, max=%.3f, mean=%.3f, threshold=%.3f\n",
		       min_dist, max_dist, mean_dist, this->metric->mating_threshold);
	}
	
	DYNAMICM res = linear_assignment::getInstance()->gate_cost_matrix(
		this->kf, cost_matrix, tracks, dets, track_indices, detection_indices, this->mc_lambda);
	
	// Debug: print final cost matrix statistics after gating
	if (res.rows() > 0 && res.cols() > 0) {
		float min_cost = res.minCoeff();
		float max_cost = res.maxCoeff();
		float mean_cost = res.mean();
		int valid_matches = 0;
		for (int i = 0; i < res.rows(); i++) {
			for (int j = 0; j < res.cols(); j++) {
				if (res(i, j) < this->metric->mating_threshold) {
					valid_matches++;
				}
			}
		}
		printf("[DEBUG] Gated cost matrix: min=%.3f, max=%.3f, mean=%.3f, valid_matches=%d/%d\n",
		       min_cost, max_cost, mean_cost, valid_matches, res.rows() * res.cols());
	}
	
	return res;
}

DYNAMICM
tracker::iou_cost(std::vector<Track>& tracks, const DETECTIONS& dets,
	const std::vector<int>& track_indices, const std::vector<int>& detection_indices)
{
	//!!!python diff: track_indices && detection_indices will never be None.
	//    if(track_indices.empty() == true) {
	//        for(size_t i = 0; i < tracks.size(); i++) {
	//            track_indices.push_back(i);
	//        }
	//    }
	//    if(detection_indices.empty() == true) {
	//        for(size_t i = 0; i < dets.size(); i++) {
	//            detection_indices.push_back(i);
	//        }
	//    }
	int rows = track_indices.size();
	int cols = detection_indices.size();
	DYNAMICM cost_matrix = Eigen::MatrixXf::Zero(rows, cols);
	int skipped_count = 0;
	for (int i = 0; i < rows; i++) {
		int track_idx = track_indices[i];
		if (tracks[track_idx].time_since_update > 1) {
			cost_matrix.row(i) = Eigen::RowVectorXf::Constant(cols, INFTY_COST);
			skipped_count++;
			continue;
		}
		DETECTBOX bbox = tracks[track_idx].to_tlwh();
		int csize = detection_indices.size();
		DETECTBOXSS candidates(csize, 4);
		for (int k = 0; k < csize; k++)
			candidates.row(k) = dets[detection_indices[k]].tlwh;
		Eigen::RowVectorXf iou_values = iou(bbox, candidates);
		Eigen::RowVectorXf rowV = (1. - iou_values.array()).matrix().transpose();
		cost_matrix.row(i) = rowV;
		
		// Debug: print IOU values for first track (sample)
		if (i == 0 && rows > 0) {
			float max_iou = iou_values.maxCoeff();
			float mean_iou = iou_values.mean();
			printf("[DEBUG] Track[%d] IOU: max=%.3f, mean=%.3f, bbox=[%.1f,%.1f,%.1f,%.1f]\n",
			       track_idx, max_iou, mean_iou, bbox[0], bbox[1], bbox[2], bbox[3]);
		}
	}
	
	// Debug: print IOU cost statistics
	if (rows > 0 && cols > 0 && skipped_count < rows) {
		float min_iou_cost = cost_matrix.minCoeff();
		float max_iou_cost = cost_matrix.maxCoeff();
		float mean_iou_cost = cost_matrix.mean();
		int valid_iou_matches = 0;
		for (int i = 0; i < rows; i++) {
			for (int j = 0; j < cols; j++) {
				if (cost_matrix(i, j) < this->max_iou_distance) {
					valid_iou_matches++;
				}
			}
		}
		printf("[DEBUG] IOU cost: min=%.3f, max=%.3f, mean=%.3f, threshold=%.3f, valid_matches=%d/%d, skipped=%d\n",
		       min_iou_cost, max_iou_cost, mean_iou_cost, this->max_iou_distance, 
		       valid_iou_matches, rows * cols, skipped_count);
	}
	
	return cost_matrix;
}

Eigen::VectorXf tracker::iou(DETECTBOX& bbox, DETECTBOXSS& candidates)
{
	float bbox_tl_1 = bbox[0];
	float bbox_tl_2 = bbox[1];
	float bbox_br_1 = bbox[0] + bbox[2];
	float bbox_br_2 = bbox[1] + bbox[3];
	float area_bbox = bbox[2] * bbox[3];

	Eigen::Matrix<float, -1, 2> candidates_tl;
	Eigen::Matrix<float, -1, 2> candidates_br;
	candidates_tl = candidates.leftCols(2);
	candidates_br = candidates.rightCols(2) + candidates_tl;

	int size = int(candidates.rows());
	//    Eigen::VectorXf area_intersection(size);
	//    Eigen::VectorXf area_candidates(size);
	Eigen::VectorXf res(size);
	for (int i = 0; i < size; i++) {
		float tl_1 = std::max(bbox_tl_1, candidates_tl(i, 0));
		float tl_2 = std::max(bbox_tl_2, candidates_tl(i, 1));
		float br_1 = std::min(bbox_br_1, candidates_br(i, 0));
		float br_2 = std::min(bbox_br_2, candidates_br(i, 1));

		float w = br_1 - tl_1;
		w = (w < 0 ? 0 : w);
		float h = br_2 - tl_2;
		h = (h < 0 ? 0 : h);
		float area_intersection = w * h;
		float area_candidates = candidates(i, 2) * candidates(i, 3);
		res[i] = area_intersection / (area_bbox + area_candidates - area_intersection);
	}
	//#ifdef MY_inner_DEBUG
	//        std::cout << res << std::endl;
	//#endif
	return res;
}

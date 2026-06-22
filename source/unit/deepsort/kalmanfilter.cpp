#include "kalmanfilter.h"
#include <Eigen/Cholesky>
// sisyphus
const double KalmanFilter::chi2inv95[10]
	= { 0, 3.8415, 5.9915, 7.8147, 9.4877, 11.070, 12.592, 14.067, 15.507, 16.919 };
KalmanFilter::KalmanFilter()
{
	int ndim = 4;
	double dt = 1.;

	_motion_mat = Eigen::MatrixXf::Identity(8, 8);
	for (int i = 0; i < ndim; i++) {
		_motion_mat(i, ndim + i) = dt;
	}
	_update_mat = Eigen::MatrixXf::Identity(4, 8);

	// Increased process noise for fast-moving scenarios
	// Original: 1./20 and 1./160
	// Increased to adapt to rapid camera movement
	this->_std_weight_position = 1. / 15;  // Increased from 1./20
	this->_std_weight_velocity = 1. / 120;  // Increased from 1./160
}

KAL_DATA KalmanFilter::initiate(const DETECTBOX& measurement)
{
	DETECTBOX mean_pos = measurement;
	DETECTBOX mean_vel;
	for (int i = 0; i < 4; i++)
		mean_vel(i) = 0;

	KAL_MEAN mean;
	for (int i = 0; i < 8; i++) {
		if (i < 4)
			mean(i) = mean_pos(i);
		else
			mean(i) = mean_vel(i - 4);
	}

	KAL_MEAN std;
	std(0) = 2 * _std_weight_position * measurement[3];
	std(1) = 2 * _std_weight_position * measurement[3];
	std(2) = 1e-2;
	std(3) = 2 * _std_weight_position * measurement[3];
	std(4) = 10 * _std_weight_velocity * measurement[3];
	std(5) = 10 * _std_weight_velocity * measurement[3];
	std(6) = 1e-5;
	std(7) = 10 * _std_weight_velocity * measurement[3];

	KAL_MEAN tmp = std.array().square();
	KAL_COVA var = tmp.asDiagonal();
	return std::make_pair(mean, var);
}

void KalmanFilter::predict(KAL_MEAN& mean, KAL_COVA& covariance, int time_since_update)
{
	// revise the data;
	// Dynamically adjust process noise based on time_since_update
	// Longer time without update -> larger uncertainty
	float position_scale = 1.0f;
	float velocity_scale = 1.0f;
	if (time_since_update > 0) {
		// Increase uncertainty for tracks that haven't been updated recently
		// Each frame without update increases uncertainty by 10% for position, 5% for velocity
		position_scale = 1.0f + time_since_update * 0.1f;
		velocity_scale = 1.0f + time_since_update * 0.05f;
	}
	
	DETECTBOX std_pos;
	std_pos << _std_weight_position * mean(3) * position_scale,
	          _std_weight_position * mean(3) * position_scale,
	          1e-2,
	          _std_weight_position * mean(3) * position_scale;
	DETECTBOX std_vel;
	std_vel << _std_weight_velocity * mean(3) * velocity_scale,
	           _std_weight_velocity * mean(3) * velocity_scale,
	           1e-5,
	           _std_weight_velocity * mean(3) * velocity_scale;
	KAL_MEAN tmp;
	tmp.block<1, 4>(0, 0) = std_pos;
	tmp.block<1, 4>(0, 4) = std_vel;
	tmp = tmp.array().square();
	KAL_COVA motion_cov = tmp.asDiagonal();
	KAL_MEAN mean1 = this->_motion_mat * mean.transpose();
	KAL_COVA covariance1 = this->_motion_mat * covariance * (_motion_mat.transpose());
	covariance1 += motion_cov;

	mean = mean1;
	covariance = covariance1;
}

KAL_HDATA KalmanFilter::project(const KAL_MEAN& mean, const KAL_COVA& covariance, float confidence)
{
	DETECTBOX std;
	std << _std_weight_position * mean(3), _std_weight_position * mean(3), 1e-1,
		_std_weight_position * mean(3);
	
	// NSA Kalman algorithm from GIAOTracker:
	// Rk = (1 - ck) * Rk
	// where Rk is the preset constant measurement noise covariance
	// and ck is the detection confidence score at state k
	// High confidence -> lower measurement noise -> more trust in detection
	if (confidence > 0.0f && confidence < 1.0f) {
		std = std * (1.0f - confidence);
	}
	
	KAL_HMEAN mean1 = _update_mat * mean.transpose();
	KAL_HCOVA covariance1 = _update_mat * covariance * (_update_mat.transpose());
	Eigen::Matrix<float, 4, 4> diag = std.asDiagonal();
	diag = diag.array().square().matrix();
	covariance1 += diag;
	//    covariance1.diagonal() << diag;
	return std::make_pair(mean1, covariance1);
}

KAL_DATA
KalmanFilter::update(const KAL_MEAN& mean, const KAL_COVA& covariance, const DETECTBOX& measurement, float confidence)
{
	KAL_HDATA pa = project(mean, covariance, confidence);
	KAL_HMEAN projected_mean = pa.first;
	KAL_HCOVA projected_cov = pa.second;

	// chol_factor, lower =
	// scipy.linalg.cho_factor(projected_cov, lower=True, check_finite=False)
	// kalmain_gain =
	// scipy.linalg.cho_solve((cho_factor, lower),
	// np.dot(covariance, self._upadte_mat.T).T,
	// check_finite=False).T
	Eigen::Matrix<float, 4, 8> B = (covariance * (_update_mat.transpose())).transpose();
	Eigen::Matrix<float, 8, 4> kalman_gain = (projected_cov.llt().solve(B)).transpose(); // eg.8x4
	Eigen::Matrix<float, 1, 4> innovation = measurement - projected_mean; // eg.1x4
	auto tmp = innovation * (kalman_gain.transpose());
	KAL_MEAN new_mean = (mean.array() + tmp.array()).matrix();
	KAL_COVA new_covariance = covariance - kalman_gain * projected_cov * (kalman_gain.transpose());
	return std::make_pair(new_mean, new_covariance);
}

Eigen::Matrix<float, 1, -1> KalmanFilter::gating_distance(const KAL_MEAN& mean,
	const KAL_COVA& covariance, const std::vector<DETECTBOX>& measurements, bool only_position)
{
	KAL_HDATA pa = this->project(mean, covariance);
	if (only_position) {
		printf("not implement!");
		exit(0);
	}
	KAL_HMEAN mean1 = pa.first;
	KAL_HCOVA covariance1 = pa.second;

	//    Eigen::Matrix<float, -1, 4, Eigen::RowMajor> d(size, 4);
	DETECTBOXSS d(measurements.size(), 4);
	int pos = 0;
	for (DETECTBOX box : measurements) {
		d.row(pos++) = box - mean1;
	}
	// Eigen::Matrix<float, -1, -1, Eigen::RowMajor> factor = covariance1.llt().matrixL();
	// Eigen::Matrix<float, -1, -1> z
	// 	= factor.triangularView<Eigen::Lower>().solve<Eigen::OnTheRight>(d).transpose();
	// auto zz = ((z.array()) * (z.array())).matrix();
	// auto square_maha = zz.colwise().sum();

    const Eigen::Matrix<float, 4, 4, Eigen::RowMajor> factor = covariance1.llt().matrixL();
    const Eigen::MatrixXf z = factor.triangularView<Eigen::Lower>().solve(d.transpose()); // 4 x N
    const Eigen::RowVectorXf square_maha = z.array().square().colwise().sum(); // 1 x N
return square_maha;
}

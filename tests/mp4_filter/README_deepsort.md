# DeepSort Multi-Object Tracking Test

## Overview

This test demonstrates the DeepSort multi-object tracking algorithm integrated with YOLOv8 detection on darwin (macOS) platform with MPS acceleration.

## Architecture

The DeepSort tracking pipeline consists of three stages:

1. **Object Detection** (YOLOv8): Detects objects in each frame
2. **Feature Extraction** (OSNet): Extracts appearance features for each detected object
3. **Multi-Object Tracking** (DeepSort): Associates detections across frames and assigns tracking IDs

## Prerequisites

### Models Required

1. **Detection Model**: YOLOv8 TorchScript model
   - Path: `data/yolov8n_mps.torchscript`
   - Should already exist in the project

2. **Feature Extraction Model**: OSNet ReID TorchScript model
   - Path: `data/osnet_reid.torchscript`
   - Generate with: `cd data && conda run -n cv python download_reid_model.py`

### Build Requirements

- Meson build system
- GStreamer 1.0
- OpenCV
- LibTorch with MPS support
- Eigen3

## Usage

### Basic Usage

```bash
cd tests/mp4_filter
chmod +x mp4_deepsort.sh
./mp4_deepsort.sh
```

This will process the default test video and output `deepsort_output.mp4` with tracking IDs.

### Advanced Usage

```bash
./mp4_deepsort.sh [OPTIONS]

Options:
  -m, --detect-model FILE    Specify detection model path
  -e, --feature-model FILE   Specify feature extraction model path
  -f, --file FILE            Specify input video file
  -o, --output FILE          Specify output video file
  -h, --help                 Show help message
```

### Examples

```bash
# Process a custom video
./mp4_deepsort.sh -f ../../data/13-2.mp4

# Use custom models
./mp4_deepsort.sh -m path/to/yolov8.torchscript -e path/to/osnet.torchscript

# Specify output file
./mp4_deepsort.sh -f input.mp4 -o tracked_output.mp4
```

## Algorithm Parameters

The DeepSort processor supports the following GStreamer properties:

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| `detect-model-path` | string | `data/yolov8n_mps.torchscript` | Path to YOLOv8 detection model |
| `feature-model-path` | string | `data/osnet_reid.torchscript` | Path to feature extraction model |
| `input-size` | int | 640 | Detection model input size |
| `confidence-threshold` | float | 0.5 | Detection confidence threshold (0.0-1.0) |
| `nms-threshold` | float | 0.45 | Non-maximum suppression threshold (0.0-1.0) |
| `max-cosine-distance` | float | 0.2 | Maximum cosine distance for feature matching (0.0-1.0) |
| `nn-budget` | int | 100 | Maximum number of features to store per track |
| `max-age` | int | 30 | Maximum frames to keep alive a track without update |
| `use-mps` | boolean | true | Use Metal Performance Shaders acceleration |
| `draw-tracks` | boolean | true | Draw tracking results on output frames |

### Tuning Tips

- **Increase `confidence-threshold`** (e.g., 0.6-0.7) to reduce false positives
- **Decrease `max-cosine-distance`** (e.g., 0.1-0.15) for stricter ID matching
- **Increase `max-age`** (e.g., 50-70) to maintain tracks through occlusions
- **Increase `nn-budget`** (e.g., 200) for better long-term tracking

## Expected Output

The output video will display:

- **Bounding boxes** around tracked objects (different colors per track ID)
- **Track IDs** with format: "ID:X class_name" (e.g., "ID:5 person")
- **Consistent IDs** across frames for the same object

### Output Characteristics

- Track IDs should remain stable as objects move
- New objects get new IDs
- Lost tracks (occluded > `max_age` frames) will get new IDs if re-detected
- Colors are consistent per track ID

## Troubleshooting

### Model Not Found Error

```
Error: Feature extraction model not found
```

**Solution**: Generate the feature model:
```bash
cd ../../data
conda run -n cv python download_reid_model.py
```

### MPS Not Available Warning

```
Warning: MPS not available, using CPU device
```

**Solution**: This is normal if:
- Running on non-M1/M2 Mac
- PyTorch is not built with MPS support
- The algorithm will fall back to CPU automatically

### Low Frame Rate

**Causes**:
- Large input video resolution
- CPU fallback mode
- Too many objects in scene

**Solutions**:
- Reduce input video resolution
- Ensure MPS is working (check logs)
- Increase `confidence-threshold` to detect fewer objects

### ID Switching Issues

**Symptoms**: Track IDs change frequently for the same object

**Solutions**:
- Decrease `max-cosine-distance` for stricter matching
- Increase `nn-budget` for better feature comparison
- Ensure good lighting in video

### False Detections

**Symptoms**: Too many incorrect detections

**Solutions**:
- Increase `confidence-threshold` (try 0.6-0.8)
- Adjust `nms-threshold` (try 0.3-0.4)

## Performance Notes

### MPS Acceleration

- **Expected speedup**: 3-5x faster than CPU on M1/M2 Macs
- **Detection inference**: ~10-20ms per frame
- **Feature extraction**: ~5-10ms per detection
- **Tracking**: <1ms per frame

### Memory Usage

- Base memory: ~500MB
- Per track memory: ~5MB (with `nn_budget=100`)
- Total depends on number of active tracks

## Technical Details

### Feature Dimensions

- Feature vector size: 512 dimensions
- Feature input size: 128x256 pixels (width x height)
- Features are L2-normalized

### DeepSort Algorithm

- Uses Kalman filter for motion prediction
- Combines appearance features and motion for matching
- Hungarian algorithm for optimal assignment
- Cascade matching strategy

## Logs and Debugging

### Enable Debug Logs

```bash
export GST_DEBUG="DeepSortTracking:5"
./mp4_deepsort.sh
```

### Check Element Properties

```bash
gst-inspect-1.0 DeepSortTracking
```

## References

- [DeepSort Paper](https://arxiv.org/abs/1703.07402)
- [YOLOv8 Documentation](https://docs.ultralytics.com/)
- [OSNet ReID](https://github.com/KaiyangZhou/deep-person-reid)



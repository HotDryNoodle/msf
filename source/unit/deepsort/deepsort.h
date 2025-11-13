#include <cstdint>
#include "boxInfo.h"

typedef struct deepsort_arg {
    int64_t trackerID;
    uint32_t objectCount;
    void* apuBuffer;
    lynBoxesInfo* BoxInfo;
    int width;
    int height;
    void* targets;
    void* imageData;
    lynBoxesInfo* targetBoxInfo;
} DeepsortArg;
#ifdef __cplusplus
extern "C" {
#endif
   
   void lynCreateTracker(void* args);
   void lynDestroyTracker(void* args);
   void lynDeepsort(void* args);
   
#ifdef __cplusplus
}
#endif
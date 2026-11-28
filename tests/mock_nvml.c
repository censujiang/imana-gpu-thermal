#include <stdlib.h>
#include <string.h>
typedef struct { unsigned gpu, memory; } utilization;
int nvmlInit_v2(void) { return 0; }
int nvmlShutdown(void) { return 0; }
int nvmlDeviceGetHandleByIndex_v2(unsigned i, void **d) { if (i) return 1; *d=(void*)1; return 0; }
int nvmlDeviceGetUUID(void *d, char *s, unsigned n) { (void)d; if(n<9)return 1; strcpy(s,"GPU-mock");return 0; }
int nvmlDeviceGetTemperature(void *d,unsigned k,unsigned *v) { (void)d;(void)k;*v=42;return getenv("MOCK_FAIL")?1:0; }
int nvmlDeviceGetPowerUsage(void *d,unsigned *v) { (void)d;*v=125000;return 0; }
int nvmlDeviceGetUtilizationRates(void *d,utilization *v) { (void)d;v->gpu=100;v->memory=20;return 0; }
int nvmlDeviceGetClockInfo(void *d,unsigned k,unsigned *v) { (void)d;(void)k;*v=556;return 0; }
int nvmlDeviceGetPerformanceState(void *d,unsigned *v) { (void)d;*v=0;return 0; }

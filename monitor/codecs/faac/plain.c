#include <stddef.h>
#include "sbr.h"

SBRContext* SbrContextInit (int channels) { (void) channels; return NULL; }
void SbrContextEnd (SBRContext* c) { (void) c; }
int SbrContextGetASC (SBRContext* c, int rate, int channels, unsigned char** out, unsigned long* size) { (void) c; (void) rate; (void) channels; (void) out; (void) size; return -1; }
unsigned int SbrContextGetXOverBandwidth (SBRContext* c) { (void) c; return 0; }
void SbrContextUpdateConfig (SBRContext* c, int channels, unsigned long rate) { (void) c; (void) channels; (void) rate; }
void SbrContextProcessFrame (SBRContext* c, int channels, const bool* lfe, int count, int flush, float* in[MAX_CHANNELS], float* half[MAX_CHANNELS]) { (void) c; (void) channels; (void) lfe; (void) count; (void) flush; (void) in; (void) half; }
int SbrContextIsPresent (SBRContext* c) { (void) c; return 0; }
void SbrContextRestoreRate (SBRContext* c, unsigned long* rate, unsigned int* index, SR_INFO** info) { (void) c; (void) rate; (void) index; (void) info; }
unsigned long SbrContextGetFullRate (SBRContext* c, unsigned long rate) { (void) c; return rate; }
void SbrContextResolveRate (SBRContext* c, unsigned long* rate, unsigned int* index, SR_INFO** info) { (void) c; (void) rate; (void) index; (void) info; }
int SbrContextGetBits (SBRContext* c, struct BitStream* bits, const AACElement* element, int type) { (void) c; (void) bits; (void) element; (void) type; return 0; }

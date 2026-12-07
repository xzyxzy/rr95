#ifndef RR95_RESTROOM_PICTURES_BRIDGE_H
#define RR95_RESTROOM_PICTURES_BRIDGE_H

int rr95_restroom_every(void);
char *rr95_restroom_postcard(void);
typedef char *(__fastcall *RR95RestroomAssetPath)(const char *directory, const char *name, const char *extension);
char *rr95_restroom_asset(RR95RestroomAssetPath build, const char *directory, const char *name, const char *extension);

#endif

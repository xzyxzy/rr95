#ifndef RR95_VIDEO_BRIDGE_H
#define RR95_VIDEO_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

int rr95_videos_large(int mode);
int rr95_showroom_play(const char *stem);
/* RECT uses MCI's x, y, width, height convention. Showroom clips keep their SD footprint. */
int rr95_videos_destination(unsigned int device, void *rectangle);
typedef char *(__fastcall *RR95AssetPath)(const char *directory, const char *name, const char *extension);
/* The game's path for a clip, or where it would be when only a replacement version exists. */
char *rr95_videos_asset(RR95AssetPath build, const char *directory, const char *name, const char *extension);

#ifdef __cplusplus
}
#endif

#endif

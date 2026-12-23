#ifndef DRAGON_CLIENT_LAYOUT_H
#define DRAGON_CLIENT_LAYOUT_H

// One native-pixel layout, never a scaled framebuffer. B2 enables the
// 1280x720 profile; later batches may select another width/height and must
// refresh the drawing target and cached UI positions at the same time.
struct ClientLayout
{
	int width;
	int height;
	int worldWidth;
	int worldHeight;
};

// Compile-time storage limits only. Rendering loops use the current layout,
// never these maxima.
enum
{
	CLIENT_BASE_WIDTH = 1280,
	CLIENT_BASE_HEIGHT = 720,
	CLIENT_MAX_WIDTH = 1920,
	CLIENT_MAX_HEIGHT = 1080,
	CLIENT_MAX_WORLD_PIXELS = CLIENT_MAX_WIDTH * CLIENT_MAX_HEIGHT
};

extern ClientLayout g_ClientLayout;

inline int ClientWidth() { return g_ClientLayout.width; }
inline int ClientHeight() { return g_ClientLayout.height; }
inline int WorldWidth() { return g_ClientLayout.worldWidth; }
inline int WorldHeight() { return g_ClientLayout.worldHeight; }

#endif

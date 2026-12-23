#ifndef DRAGON_RGB565_TARGET_H
#define DRAGON_RGB565_TARGET_H

#include <windows.h>
#include <ddraw.h>
#include <stddef.h>

// Shared view of the CPU addressable, native RGB565 drawing canvas.
// One resource pixel is one canvas pixel; pitch is always in bytes and is
// queried from the backing object.  Rendering code must use Row565() rather
// than assuming that pitch == width * 2.
namespace drt {

enum { kRGB565BytesPerPixel = 2 };

struct RGB565View
{
	unsigned short* pixels;
	int width;
	int height;
	size_t pitchBytes;

	bool valid() const
	{
		return pixels != NULL && width > 0 && height > 0 &&
			pitchBytes >= (size_t)width * kRGB565BytesPerPixel;
	}
};

inline unsigned short* Row565(const RGB565View& view, int y)
{
	return (unsigned short*)((unsigned char*)view.pixels + (size_t)y * view.pitchBytes);
}

inline bool Inside565(const RGB565View& view, int x, int y)
{
	return view.valid() && x >= 0 && y >= 0 && x < view.width && y < view.height;
}

// Copy the visible width of complete rows.  Different row pitches are valid;
// callers must validate dimensions/formats before reaching here.
inline bool CopyRGB565Rows(const RGB565View& dst, const RGB565View& src)
{
	if( !dst.valid() || !src.valid() ) return false;
	if( dst.width != src.width || dst.height != src.height ) return false;
	const size_t rowBytes = (size_t)dst.width * kRGB565BytesPerPixel;
	for( int y = 0; y < dst.height; ++y )
	{
		unsigned char* d = (unsigned char*)Row565(dst, y);
		const unsigned char* s = (const unsigned char*)Row565(src, y);
		for( size_t x = 0; x < rowBytes; ++x ) d[x] = s[x];
	}
	return true;
}

} // namespace drt

// Implemented by directdraw.cpp.  The canvas is a top-down 16bpp
// BI_BITFIELDS DIB section with the RGB565 masks; its HDC therefore writes
// into exactly the same pixels that the sprite writers address.
extern "C" {
	BOOL	DRT_IsReady( void );
	BOOL	DRT_GetView( drt::RGB565View* out );
	BYTE*	DRT_GetPixelBase( void );
	DWORD	DRT_GetStride( void );
	HDC		DRT_GetGDI( void );
	void	DRT_ReleaseGDI( HDC hdc );
	void	DRT_SyncLegacyStride( void );
	BOOL	DRT_IsRGB565( const DDSURFACEDESC* desc );
	BOOL	DRT_ResizeCPUCanvas( void );
}

#endif

// Shared GDI font loader for the GDI surfaces (classic menu, HUD overlay,
// CursorTest, NPU status bar). The subsetted CJK font is linked into the exe as
// the AIO_GDI_FONT RCDATA resource and registered for this process only, so the
// container does not need system Chinese fonts.
#ifndef AIO_GDI_FONT_H
#define AIO_GDI_FONT_H

#include <windows.h>

static inline const char *aio_gdi_font_face(void) {
    static int tried;
    static HANDLE loaded;
    if (!tried) {
        tried = 1;
        HRSRC hr = FindResourceA(NULL, "AIO_GDI_FONT", RT_RCDATA);
        if (hr) {
            DWORD size = SizeofResource(NULL, hr);
            HGLOBAL hg = LoadResource(NULL, hr);
            void *data = hg ? LockResource(hg) : NULL;
            DWORD count = 0;
            if (data && size)
                loaded = AddFontMemResourceEx(data, size, NULL, &count);
        }
    }
    return loaded ? "Noto Sans CJK SC" : "Segoe UI";
}

#endif  // AIO_GDI_FONT_H

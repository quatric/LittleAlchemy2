/* The update popup (see updatebox.h). */
#include "gfx.h"
#include "updatebox.h"

void updatebox_draw(const char *title, const char *msg, const char *detail, const char *hint, int progress)
{
    const float w = 460, x = (SW - w) / 2, y = 150;
    const int hasDetail = detail && detail[0];
    const float h = progress >= 0 || hasDetail ? 170 : 150;
    fill_rect(0, 0, SW, SH, 0x000000, 110);
    rrect(x + 2, y + 5, w, h, 6, 0x000000, 70);
    rrect(x, y, w, h, 6, 0xFCC46B, 255);
    rrect(x, y, w, 40, 6, 0xFAA620, 255);
    text(fUI, SW / 2.f, y + 10, title ? title : "", 0x4D4131, 255, AL_CENTER);
    text(fSmall, SW / 2.f, y + 58, msg ? msg : "", 0x4D4131, 255, AL_CENTER);
    float row = y + 86;
    if (progress >= 0) {
        rrect(x + 30, row + 4, w - 60, 14, 7, 0x4D4131, 255);
        if (progress > 0) rrect(x + 30, row + 4, (w - 60) * progress / 100.f, 14, 7, 0x380028, 255);
        row += 30;
    } else if (hasDetail) {
        text(fSmall, SW / 2.f, row, detail, 0x380028, 255, AL_CENTER);
        row += 30;
    }
    text(fSmall, SW / 2.f, row + 10, hint ? hint : "", 0x4D4131, 255, AL_CENTER);
}

#ifndef UPDATEBOX_H
#define UPDATEBOX_H
/* The update popup, in the settings window's colours. Every console's update library (libwiiuupdate,
 * lib3dsupdate, libswitchupdate) hands over the same fields; progress is 0-100 while downloading, else -1. */
void updatebox_draw(const char *title, const char *msg, const char *detail, const char *hint, int progress);
#endif

/*
 * The highest connection descriptor fb-server serves, plus one. Every
 * per-connection table (nick[], geoloc[], the input buffers, ...) is indexed
 * by descriptor and sized by this; accept() turns away anything at or above
 * it. It used to be 256, with select() and its FD_SETSIZE behind it; the
 * event loop runs on poll() now, which has no such cap.
 */
#ifndef FB_FDLIMIT_H
#define FB_FDLIMIT_H

#define FB_MAX_FDS 1024

#endif

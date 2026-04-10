#ifndef YT_H
#define YT_H

char *yt_extract_video_id(const char *input);
char *yt_fetch_transcript(const char *video_id, const char *lang, char **err_msg);

#endif

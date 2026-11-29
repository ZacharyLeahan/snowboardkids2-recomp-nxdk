#pragma once
void profile_init(void);
long long profile_begin(void);
void profile_audio(long long begin);
void profile_end(long long begin, int present);
void profile_texture(long long begin, unsigned pixels);

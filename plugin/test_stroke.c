#include "stroke.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static void test_motion(void) {
    Stroke s = {0};
    assert(!stroke_tick(&s,true,false,0,0,0)); // hover
    assert(!stroke_tick(&s,true,true,300,600,8)); // no hover distance
    assert(!stroke_tick(&s,true,true,300,600,16));
    assert(!stroke_tick(&s,true,true,301,600,24));
    assert(stroke_tick(&s,true,true,302,600,48)); // slow
    assert(stroke_tick(&s,true,true,350,600,56)); // fast
    assert(stroke_tick(&s,true,true,350,600,120)); // short pause
    assert(!stroke_tick(&s,true,true,350,600,131));
    assert(stroke_tick(&s,true,true,300,600,140));
    assert(!stroke_tick(&s,false,true,301,600,148)); // focus lost / muted
    assert(!stroke_tick(&s,true,true,401,600,156));
    assert(!stroke_tick(&s,true,false,401,600,164));
    assert(!stroke_tick(&s,true,true,20,20,172));
    assert(stroke_tick(&s,true,true,21,21,180));
    assert(!stroke_tick(&s,true,false,30,30,188)); // lift
    assert(!stroke_tick(&s,false,true,0,0,200)); // started outside
    assert(!stroke_tick(&s,true,true,30,0,210));
    puts("PASS hover, press, movement, pause, resume, focus, mute, lift and outside press");
}

static void test_wav(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f && fseek(f,0,SEEK_END)==0);
    long length = ftell(f);
    assert(length > 44 && (unsigned long)length <= MAX_WAVE);
    size_t size = (size_t)length;
    rewind(f);
    unsigned char *buf = malloc(size);
    assert(buf && fread(buf,1,size,f) == (size_t)size);
    fclose(f);
    Clip clip;
    assert(parse_wave(buf,size,&clip) && clip.channels == 1 && clip.rate == 22050);
    assert(clip.samples == buf+44 && clip.length == size-44);
    assert(!parse_wave(buf,size-1,&clip));
    buf[20] = 3;
    assert(!parse_wave(buf,size,&clip)); // float
    buf[20] = 1;
    buf[36] = 'x';
    assert(!parse_wave(buf,size,&clip)); // missing data
    buf[36] = 'd';
    memset(buf+40,255,4);
    assert(!parse_wave(buf,size,&clip)); // oversized chunk
    free(buf);
    printf("PASS parse and malformed variants of %s\n", path);
}

int main(int argc, char **argv) {
    assert(argc == 5);
    test_motion();
    for (int i = 1; i < argc; ++i) test_wav(argv[i]);
    unsigned char stereo[] = {
        'R','I','F','F', 50,0,0,0, 'W','A','V','E',
        'J','U','N','K', 1,0,0,0, 7,0,
        'f','m','t',' ', 16,0,0,0, 1,0,2,0, 0x80,0xbb,0,0,
        0,0xee,2,0, 4,0,16,0, 'd','a','t','a', 4,0,0,0, 1,2,3,4};
    Clip clip;
    assert(parse_wave(stereo,sizeof(stereo),&clip) && clip.rate==48000 &&
           clip.channels==2 && clip.length==4 && clip.samples[3]==4);
    for (size_t i=8; i<sizeof(stereo); ++i) {
        stereo[4]=(unsigned char)(i-8);
        assert(!parse_wave(stereo,i,&clip));
    }
    unsigned char ext[84] = {0};
    memcpy(ext,stereo,46);
    ext[4]=74;
    ext[26]=40;
    ext[30]=0xfe;
    ext[31]=0xff;
    ext[46]=22;
    ext[48]=16;
    const unsigned char subtype[] = {1,0,0,0,0,0,16,0,128,0,0,170,0,56,155,113};
    memcpy(ext+54,subtype,16);
    memcpy(ext+70,stereo+46,12);
    assert(parse_wave(ext,sizeof(ext),&clip) && clip.samples==ext+78);
    ext[54]=3;
    assert(!parse_wave(ext,sizeof(ext),&clip));
    puts("PASS custom stereo, padded metadata, truncation, extensible PCM and trailing bytes");
    return 0;
}

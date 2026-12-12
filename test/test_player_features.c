#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/letter.h"
#include "../src/panel_input.h"
#include "../src/quality.h"
#include "../src/subs.h"

static void subtitles(void)
{
    subs_t track;
    const char *vtt = "WEBVTT\n\n00:01.000 --> 00:02.500\n<i>你好</i> &amp; Grüße — 日本語!\n\n";
    assert(subs_parse(&track, vtt) == 1);
    assert(!strcmp(subs_at(&track, 1.5), "你好 & Grüße — 日本語!"));
    assert(!subs_at(&track, 2.5));
    subs_free(&track);
    const char *ass = "[Events]\nDialogue: 0,0:00:01.00,0:00:04.00,Default,,0,0,0,,Привет\\N世界\n";
    assert(subs_parse(&track, ass) == 1);
    assert(!strcmp(subs_at(&track, 2), "Привет\n世界"));
    subs_free(&track);
    const char *word = "ü界😀\xe2";
    assert(letter_next(&word) == 252 && letter_next(&word) == 0x754c);
    assert(letter_next(&word) == 0x1f600);
    assert(letter_next(&word) == 0xfffd && !*word);
    char classic[] = "Grüße";
    text_437(classic);
    assert(!strcmp(classic,"Gr\x81\xe1" "e"));
}

static void controls(void)
{
    panel_drag d = {0};
    double seek = -1;
    assert(panel_event(&d,1,1,10,60,1,90,&seek) == PANEL_WAKE && !d.dragging);
    assert(panel_event(&d,0,0,10,60,0,90,&seek) == PANEL_NONE && seek < 0);
    assert(panel_event(&d,1,1,160,60,0,90,&seek) == PANEL_NONE && d.target == 45);
    assert(panel_event(&d,0,1,315,120,0,90,&seek) == PANEL_NONE && d.target == 89 && seek < 0);
    assert(panel_event(&d,0,0,0,0,0,90,&seek) == PANEL_NONE && seek == 89 && !d.dragging);
    seek = -1;
    panel_event(&d,0,0,0,0,0,90,&seek);
    assert(seek < 0);
    panel_event(&d,1,1,12,60,0,0,&seek);
    assert(!d.dragging);
    assert(panel_event(&d,1,1,160,118,0,90,&seek) == PANEL_PAUSE);
    assert(panel_event(&d,1,1,86,166,0,90,&seek) == PANEL_POSITION);
    assert(panel_event(&d,1,1,280,166,0,90,&seek) == PANEL_LARGER);
    assert(panel_event(&d,1,1,280,202,0,90,&seek) == PANEL_LOUDER);
    assert(panel_event(&d,1,1,36,118,0,90,&seek) == PANEL_STOP);
    assert(panel_event(&d,1,1,280,118,0,90,&seek) == PANEL_NEXT);
    assert(panel_event(&d,0,1,280,118,0,90,&seek) == PANEL_NONE);
}

int main(void)
{
    subtitles();
    controls();
    assert(QUALITY_DEFAULT == 480 && quality_load(0) == 480);
    assert(quality_load(360) == 480 && quality_load(480) == 480);
    assert(quality_load(720) == 720);
    assert(quality_toggle(480) == 720 && quality_toggle(720) == 480);
    puts("UTF-8 cues, touch gestures and quality presets passed");
}

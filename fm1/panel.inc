/* Shared by the FM-1 front panel and the DUB-1 host platform. */
#include "jam.h"
#include "wire.h"

enum { JAM_STORE = 0x4a31 };
static uint8_t file_buffer[MAX_FILE] JAM_POOL;
enum { PAGE_JAM, PAGE_SCALE, PAGE_PROGRESSION, PAGE_MIXER, PAGE_CHORD, PAGE_PINGS, PAGE_BASS, PAGE_DRUMS, PAGE_SET };
static int page, part_editor, edit_slot, show_load;
static const char *const pitch_names[] = {"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
static const char *const scales[] = {"MAJOR","MINOR","DORIAN","MIXO","LYDIAN","PHRYG","LOCR","MAJ PENT","MIN PENT","CUSTOM","RYUKYU"};
/* The panel lists all presets before Custom. Set files keep their original IDs. */
static int scale_position(int id) {
    return id == CUSTOM_SCALE ? SCALE_COUNT-1 : id > CUSTOM_SCALE ? id-1 : id;
}
static int scale_at(int pos) {
    if (pos < 0) return MAJOR_SCALE;
    if (pos >= SCALE_COUNT-1) return CUSTOM_SCALE;
    return pos < CUSTOM_SCALE ? pos : pos+1;
}
static const char *const slot_types[] = {"GEN","WRITE","HOLD"};
static const char *const qualities[] = {"MAJ","MIN","DIM","SUS4","FIFTH","ROOT"};
static const char *const extensions[] = {"TRIAD","7","MAJ7","9","13"};
static const uint8_t white[] = {0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
static const char *const global_labels[] = {"TEMPO","ROOT","SCALE","SWING","TYPE","ROOT","CHORD","EXT"};
enum { SLOT_KNOB = 8 };
static const struct {
    const char *title;
    int button, knobs[4];
} pages[] = {
    [PAGE_JAM] = {"GROOVE 1/4", B_HOME, {PULSE, ENERGY, VARY, ECHO}},
    [PAGE_SCALE] = {"SCALE 2/4", B_HOME, {G_TEMPO,G_ROOT,G_SCALE,G_SWING}},
    [PAGE_PROGRESSION] = {"PROGRESSION 3/4", B_HOME, {SLOT_KNOB,G_SLOT_TYPE,G_QUALITY,G_EXTENSION}},
    [PAGE_MIXER] = {"MIXER", B_HOME, {0}},
    [PAGE_CHORD] = {"CHORD", B_ENV, {0}},
    [PAGE_PINGS] = {"PINGS", B_ARP, {0}},
    [PAGE_BASS] = {"BASS", B_LFO, {0}},
    [PAGE_DRUMS] = {"DRUMS", B_SEQ, {0}},
    [PAGE_SET] = {"SET", B_EDIT, {PULSE, ENERGY, VARY, ECHO}}
};
static const int overview[] = {[PAGE_CHORD]=CH_OV,[PAGE_PINGS]=LD_PHRASE,[PAGE_BASS]=BA_OV,[PAGE_DRUMS]=DR_KIT};
static int part_page(void) { return page >= PAGE_MIXER && page <= PAGE_DRUMS; }
static int lead_page(void) { return page == PAGE_PINGS && (part_editor <= LD_MIX || part_editor == LD_TIMING); }
static int ending_edit;
static int drum_lane(void) { return part_editor - DR_KICK; }

static uint32_t last_buttons, last_keys, message_ms;
static char message[36];

int jam_persist(const uint8_t *p, unsigned n) {
    if (jam_playing || plat_fs_begin(JAM_STORE, 0, n, 1))
        return 0;
    if (plat_fs_put(p, n) || plat_fs_commit()) {
        plat_fs_abort();
        return 0;
    }
    return 1;
}

static int load_saved(void) {
    uint32_t size;
    plat_fs_scan();
    for (unsigned nth = 0;; ++nth) {
        int f = plat_fs_find(JAM_STORE, 0, nth, &size);
        if (f < 0)
            break;
        if (size <= MAX_FILE && !plat_fs_read(f, 0, file_buffer, size) &&
            jam_decode(file_buffer, size, &jam_set))
            return 1;
    }
    jam_init();
    return 0;
}

static void ui_say(const char *a, const char *b) {
    unsigned i = 0;
    while (*a && i < sizeof message - 1)
        message[i++] = *a++;
    if (*b && i < sizeof message - 1)
        message[i++] = ' ';
    while (*b && i < sizeof message - 1)
        message[i++] = *b++;
    message[i] = 0;
    message_ms = plat_ms();
}

static void ui_splash(int frame) {
    if (frame)
        return;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 92, 240, &FONT_B, "JAM-1", C_HI, 1);
    draw_text_box(0, 132, 240, &FONT_S, "GENERATIVE INSTRUMENT", C_WHITE, 1);
}

static const char *const result_name[] = {"OK",    "WAIT",       "SLOTS FULL", "TAKE TOO DENSE",
                                          "EMPTY", "STOP FIRST", "INVALID", "PARTS LOCKED"};
static void show_result(int rc) { ui_say(result_name[rc], ""); }

static void capture_slot(int slot) {
    if (slot < 0)
        slot = !jam_take(0) ? 0 : !jam_take(1) ? 1 : -1;
    uint32_t bar;
    int rc = jam_capture(slot, &bar);
    char line[25], digits[16];
    if (rc == JAM_WAIT) {
        fmt_int(digits, (int)(bar >= 5 ? 0 : bar ? 5 - bar : 4));
        ui_say("BARS TO GO", digits);
    } else if (rc)
        show_result(rc);
    else {
        fmt_int(line, (int)(bar - 4));
        unsigned n = 0;
        while (line[n])
            ++n;
        line[n++] = '-';
        fmt_int(line + n, (int)(bar - 1));
        ui_say(slot ? "B  BARS" : "A  BARS", line);
    }
}

typedef struct { uint32_t time; int direction; } KnobTurn;
static KnobTurn turns[5];

static int knob_delta(int knob, int delta) {
    KnobTurn *turn = &turns[knob];
    uint32_t now = plat_ms(), elapsed = now - turn->time;
    int direction = delta > 0 ? 1 : -1;
    int factor = 1;
    if (turn->direction == direction && elapsed < 180) {
        unsigned per_detent = elapsed / (unsigned)(direction * delta);
        factor = per_detent <= 45 ? 4 : per_detent <= 100 ? 2 : 1;
    }
    *turn = (KnobTurn){now, direction};
    return factor * delta;
}

static void ui_input_only(void) {
    int old_page = page, old_editor = part_editor;
    uint32_t held = plat_buttons(), keys = plat_keys();
    uint32_t buttons = held & ~last_buttons, down = keys & ~last_keys, up = last_keys & ~keys;
    last_buttons = held;
    last_keys = keys;
    if (buttons & (1u << B_PLAY)) {
        uint32_t f = jam_guard();
        if (jam_playing)
            jam_stop();
        else
            jam_start(page == PAGE_SET ? JAM_SET : jam_mode);
        jam_unguard(f);
        if (page == PAGE_SET && !jam_set.count)
            ui_say("ORDER IS EMPTY", "");
    }
    if (buttons & (1u << B_GLO))
        show_load = !show_load;
    if ((buttons & (1u << B_SEQ)) && (held & (1u << B_EDIT))) {
        if (jam_playing)
            show_result(JAM_BUSY);
        else
            page = page == PAGE_SET ? PAGE_JAM : PAGE_SET;
    } else {
        for (int p = PAGE_CHORD; p <= PAGE_DRUMS; ++p)
            if (buttons & (1u << pages[p].button)) {
                int first = overview[p], count = p == PAGE_DRUMS ? 6 : p == PAGE_PINGS ? 5 : 3;
                if (p == PAGE_PINGS && page == p && part_editor == PI_TONE)
                    part_editor = LD_TIMING;
                else if (p == PAGE_PINGS && part_editor == LD_TIMING)
                    part_editor = LD_PHRASE;
                else part_editor = page == p ? first + (part_editor-first+1)%count : first;
                page = p;
            }
    }
    if (buttons & (1u << B_HOME)) {
        page = page < PAGE_MIXER ? page+1 : PAGE_JAM;
        if (page == PAGE_MIXER) part_editor = GLOBAL_MIX;
    }
    int learn_page = page == PAGE_PINGS && part_editor == LD_TIMING;
    if (!learn_page && jam_learn_count() >= 0) jam_learn_cancel();
    if (buttons & (1u << B_SEL)) {
        if (page == PAGE_JAM) {
            int band = !!(held & (1u << B_EDIT));
            int start_bar;
            int rc = jam_groove_generate(band,&start_bar);
            if (rc) show_result(rc);
            else {
                char at[16] = "BAR ";
                if (start_bar > 0) fmt_int(at+4,start_bar);
                ui_say(band ? "NEW BAND" : "NEW LEAD",
                       start_bar < 0 ? "NEXT LIVE" : start_bar ? at : "READY");
            }
        } else if (lead_page()) {
            ending_edit = !!(held & (1u << B_EDIT));
            jam_lead_generate(ending_edit);
            ui_say(ending_edit ? "NEW ENDING" : "NEW PHRASE",jam_mode != JAM_LIVE ? "NEXT LIVE" : jam_playing ? "NEXT PHRASE" : "");
        }
        if (page == PAGE_SCALE || page == PAGE_PROGRESSION)
            jam_generate(page == PAGE_PROGRESSION);
        if (page == PAGE_DRUMS)
            jam_drum_generate(drum_lane());
    }
    if (buttons & (1u << B_SAVE)) {
        int n = jam_encode(file_buffer, MAX_FILE);
        if (jam_playing)
            show_result(JAM_BUSY);
        else if (n && jam_persist(file_buffer, (unsigned)n)) {
            jam_dirty = 0;
            ui_say("SET SAVED", "");
        } else
            ui_say("SAVE FAILED", "");
    }
    if (buttons & (1u << B_REC)) {
        if (learn_page && (held & (1u << B_EDIT))) {
            if (jam_learn_count() < 0) jam_learn_begin();
            else ui_say(jam_learn_finish() ? "PLAY 2-4 NOTES" : "MOTIF READY","");
        } else if (page == PAGE_SET)
            show_result(jam_order(-1));
        else
            capture_slot(-1);
    }
    if (page == PAGE_SCALE || page == PAGE_PROGRESSION) {
        if (held & (1u << B_EDIT)) {
            if (page == PAGE_SCALE && jam_set.harmony.scale == CUSTOM_SCALE) {
                for (int key = 0; key < NKEYS; ++key)
                    if (down & (1u << key)) jam_toggle_scale_note((5 + key) % 12);
            } else {
                for (int i = 0; page == PAGE_SCALE && i < 3; ++i)
                    if (down & (1u << white[i])) jam_global_edit(G_SCALE, 0, i);
            }
        } else {
            for (int key = 0; key < NKEYS; ++key)
                if (down & (1u << key))
                    jam_global_edit(page == PAGE_SCALE ? G_ROOT : G_CHORD_ROOT, edit_slot, (5 + key) % 12);
        }
    }
    if (page == PAGE_DRUMS && drum_lane() >= 0)
        for (int step = 0; step < 16; ++step)
            if (down & (1u << white[step])) jam_drum_step(drum_lane(),step,held & (1u << B_EDIT));
    if (learn_page && jam_learn_count() >= 0) {
        uint32_t ms = plat_ms(), flags = jam_guard();
        for (int key=0; key<NKEYS; ++key) {
            if (up & (1u<<key)) jam_learn_key(53+key,0,ms);
            if (down & (1u<<key)) jam_learn_key(53+key,1,ms);
        }
        jam_unguard(flags);
    } else if (lead_page() && (down & (1u<<white[0]))) jam_lead_toggle();
    if (page == PAGE_JAM && (down & ((1u<<white[7]) | (1u<<white[8])))) {
        int cue = down & (1u<<white[8]) ? CUE_FILL : CUE_BREAK;
        if (jam_cue(cue)) ui_say("PLAY LIVE FIRST","");
        else ui_say(cue == CUE_FILL ? "FILL" : "BREAK","NEXT BAR");
    }
    for (int i = 0; i < 7; ++i)
        if (down & (1u << white[i])) {
            if (page == PAGE_SET) {
                if (i < 2)
                    show_result(jam_order(i));
            } else if (page != PAGE_JAM) {
                continue;
            } else if (held & (1u << B_EDIT)) {
                if (i < 2)
                    capture_slot(i);
            } else {
                uint32_t f = jam_guard();
                int rc = i == 5 ? jam_queue(JAM_LIVE) : i < 2 ? jam_queue(i) : jam_lock(i == 6 ? LEAD : i - 2);
                jam_unguard(f);
                if (rc)
                    show_result(rc);
            }
        }
    if (page != old_page || part_editor != old_editor)
        for (int i=0; i<5; ++i) turns[i].direction = 0;
    int algorithm = plat_enc(EN_ALGO);
    if (algorithm && page == PAGE_JAM)
        jam_part_knob(BAND_FEEL,jam_part_value(BAND_FEEL)+algorithm);
    if (algorithm && part_page()) {
        int k = jam_page_control(part_editor,-1);
        jam_part_knob(k,jam_part_value(k)+(page == PAGE_MIXER ? knob_delta(4,algorithm) : algorithm));
    }
    for (int i = 0; i < 4; ++i) {
        int delta = plat_enc(EN_K1 + i);
        int k = part_page() ? jam_page_control(part_editor,i) : pages[page].knobs[i];
        if (!delta || k < 0) continue;
        if (part_page() ? jam_part_max(k) - jam_control_min(k) >= 32 :
            page == PAGE_SCALE ? k == G_TEMPO : page != PAGE_PROGRESSION)
            delta = knob_delta(i, delta);
        if (page == PAGE_PROGRESSION && k == SLOT_KNOB) {
            int slot = edit_slot + delta;
            edit_slot = slot < 0 ? 0 : slot > 4 ? 4 : slot;
        } else if (page == PAGE_SCALE && k == G_SCALE)
            jam_global_edit(k, edit_slot, scale_at(scale_position(jam_set.harmony.scale) + delta));
        else if (page == PAGE_SCALE || page == PAGE_PROGRESSION)
            jam_global_edit(k, edit_slot, jam_global_value(k, edit_slot) + delta);
        else if (part_page())
            jam_part_knob(k, jam_part_value(k) + delta);
        else
            jam_knob(i, jam_knobs[i] + delta);
    }
}

static void ui_init(void) {
    last_buttons = plat_buttons();
    last_keys = plat_keys();
    page = PAGE_JAM;
    edit_slot = 0;
    for (int i=0; i<5; ++i) turns[i].direction = 0;
    message[0] = 0;
    lcd_fill(0, 0, 240, 240, C_BLACK);
}

static void chord_text(char *out, int packed) {
    static const char *const suffix[] = {"","m","dim","sus4","5","(1)"};
    static const char *const ext[] = {"","7","maj7","9","13"};
    int quality = (packed >> 4) & 15;
    const char *extension = ext[packed >> 8];
    const char *pieces[] = {pitch_names[packed & 15], quality == SUS4_CHORD ? extension : suffix[quality],
                             quality == SUS4_CHORD ? suffix[quality] : extension};
    for (int i = 0; i < 3; ++i)
        for (const char *c = pieces[i]; *c; ++c) *out++ = *c;
    *out = 0;
}

/* Fixed arc coordinates keep floating-point trigonometry out of the display loop. */
static void draw_dial(int x, const char *caption, const char *value, int position, int maximum) {
    static const int8_t arc[][2] = {{-14,14},{-18,8},{-20,0},{-18,-8},{-14,-14},{-8,-18},
                                    {0,-20},{8,-18},{14,-14},{18,-8},{20,0},{18,8},{14,14}};
    cv_begin(60, 70, C_BLACK);
    int tick = maximum ? (position * 12 + maximum / 2) / maximum : 0;
    for (int i = 1; i <= 12; ++i)
        cv_line(30+arc[i-1][0],24+arc[i-1][1],30+arc[i][0],24+arc[i][1],
                maximum && i <= tick ? C_HI : C_DIM);
    if (maximum) {
        cv_line(30+arc[tick][0],24+arc[tick][1],30+arc[tick][0]*3/4,24+arc[tick][1]*3/4,C_WHITE);
        if (maximum <= 12)
            for (int i = 0; i <= maximum; ++i) {
                int at = (i*12 + maximum/2)/maximum;
                cv_pset(30+arc[at][0],24+arc[at][1],C_WHITE);
            }
    }
    cv_text((60-text_w(&FONT_S,value))/2,18,&FONT_S,value,C_WHITE);
    cv_text((60-text_w(&FONT_S,caption))/2,46,&FONT_S,caption,C_GRAY);
    cv_blit(x,140);
}

static void draw_pattern(void) {
    static const char *const drums[] = {"K","S","OH","CH","CL"};
    cv_begin(240,66,C_BLACK);
    int step = jam_playing ? jam_tick/24 : -1;
    if (page == PAGE_MIXER) {
        for (int i=0; i<5; ++i) {
            int k = MIX_DRUMS+i, value = jam_part_value(k), x = 48*i;
            int h = value*40/127;
            cv_rect(x+17,0,14,40,C_LINE);
            if (h) cv_rect(x+17,40-h,14,h,C_HI);
            cv_text(x+4,44,&FONT_S,jam_control_name(k),C_WHITE);
        }
    } else if (page == PAGE_DRUMS) {
        for (int l=0; l<LANES; ++l) {
            int y = 1+13*l, pins = jam_drum_mask(l,2), hits = jam_drum_mask(l,3);
            int heard = jam_drum_mask(l,0), preview = jam_drum_mask(l,1);
            cv_text(0,y-2,&FONT_S,drums[l],l == drum_lane() ? C_HI : C_GRAY);
            for (int i=0; i<16; ++i) {
                int x = 24+13*i, bit = 1<<i;
                cv_rect(x,y,10,9,(heard & bit) ? C_AMB : C_LINE);
                if (pins & bit) {
                    cv_line(x,y+8,x+9,y+8,C_WHITE);
                    if (!(hits & bit)) cv_line(x+2,y+2,x+7,y+6,C_GRAY);
                }
                if ((heard ^ preview) & bit) cv_pset(x+5,y+1,C_WHITE);
                if (i == step) cv_line(x+4,y+9,x+6,y+9,C_HI);
            }
        }
    } else if (lead_page()) {
        uint8_t notes[64];
        jam_lead_contour(notes);
        for (int i=0; i<64; ++i) {
            int x=4+i*232/64, right=4+(i+1)*232/64;
            if (!(i%16)) cv_line(x,3,x,60,C_LINE);
            if (notes[i]) cv_rect(x,56-(notes[i]-48)*3/4,right-x,3,C_HI);
            if (i==jam_phrase_slot()*16+step) cv_line(x,2,x,60,C_WHITE);
        }
        int marked = ending_edit ? jam_lead_ending_bars() : 15;
        for (int bar=0; bar<4; ++bar)
            if (marked & (1<<bar)) cv_line(4+58*bar,62,61+58*bar,62,C_AMB);
    } else if (page == PAGE_PINGS || page == PAGE_BASS) {
        int row = page == PAGE_BASS ? 0 : 2;
        for (int i=0; i<16; ++i) {
            int x=6+i*14, note=jam_pitch_step(row,i);
            cv_line(x,4,x,60,i == step ? C_WHITE : C_LINE);
            if (note) cv_rect(x,59-(note%24)*2,12,3,C_HI);
        }
    } else if (page == PAGE_SCALE) {
        for (int note = 0; note < 12; ++note) {
            int x = 20 * note, root = note == jam_set.root;
            int in_scale = jam_edit_mask() & (1u << ((note - jam_set.root + 12) % 12));
            cv_rect(x+1,15,18,26,in_scale ? C_AMB : C_DIM);
            cv_text(x+1,18,&FONT_S,pitch_names[note],in_scale ? C_BLACK : C_WHITE);
            if (root) cv_rect(x+3,45,14,3,C_WHITE);
        }
    } else {
        for (int i=0; i<4; ++i) {
            char chord[16];
            chord_text(chord,page == PAGE_PROGRESSION ? jam_chord_info(i) : jam_played_chord(i));
            int x=i*60, selected = page == PAGE_PROGRESSION && (i == edit_slot || (i == 3 && edit_slot == 4));
            if (selected && edit_slot == 4) chord_text(chord,jam_chord_info(4));
            cv_text(x+3,1,&FONT_S,chord,selected ? C_WHITE : C_HI);
            cv_text(x+3,20,&FONT_S,selected && edit_slot == 4 ? "BEAT 3" : slot_types[jam_global_value(G_SLOT_TYPE,i)],C_GRAY);
            if (selected) cv_line(x,0,x,38,C_WHITE);
            if (i == jam_phrase_slot()) cv_rect(x+2,40,54,3,C_HI);
        }
        int info = jam_chord_info(page == PAGE_PROGRESSION ? edit_slot : -1);
        JamChord chord = {info & 15,(info>>4)&15,info>>8};
        unsigned notes = 0;
        int count = chord.extension == TRIAD ? 3 : chord.extension <= MAJ7 ? 4 : 5;
        for (int i=0;i<count;++i) notes |= 1u << ((chord.root+jam_chord_interval(chord,i))%12);
        for (int i=0;i<12;++i) {
            cv_rect(6+i*19,49,17,12,(notes & (1u<<i)) ? C_AMB : C_DIM);
            if (i == chord.root) cv_rect(12+i*19,55,4,3,C_WHITE);
        }
    }
    cv_blit(0,52);
}

static void ui_frame(void) {
    static uint32_t draw_ms, sample_ms;
    static unsigned frames, fps;
    ui_input_only();
    if (plat_ms() - draw_ms < 100)
        return;
    draw_ms = plat_ms();
    ++frames;
    if (draw_ms - sample_ms >= 1000) {
        fps = (frames * 1000 + (draw_ms - sample_ms) / 2) / (draw_ms - sample_ms);
        sample_ms = draw_ms;
        frames = 0;
    }
    const int x[4] = {0, 60, 120, 180};
    const char *const knobs[] = {"PULSE", "ENERGY", "VARY", "ECHO"};
    char number[20], label[40];

    const char *source = jam_mode == JAM_LIVE ? "LIVE" : jam_mode == JAM_SET ? "SET" : jam_mode ? "B" : "A";
    char transition[16];
    if (jam_pending != -2) {
        const char *next = jam_pending == JAM_LIVE ? "LIVE" : jam_pending ? "B" : "A";
        unsigned n = 0;
        while (*source) transition[n++] = *source++;
        transition[n++] = '>';
        while (*next) transition[n++] = *next++;
        transition[n] = 0;
        source = transition;
    }
    draw_text_box(0,0,160,&FONT_S,part_page() ? jam_pages[part_editor].name : pages[page].title,C_HI,0);
    draw_text_box(160,0,80,&FONT_S,source,C_WHITE,2);
    chord_text(label,jam_chord_info(-1));
    draw_text_box(0,20,120,&FONT_S,label,C_WHITE,0);
    fmt_int(number,jam_bar);
    unsigned n=0;
    while (number[n]) ++n;
    number[n++]='.';
    number[n++]=(char)('1'+jam_tick/JAM_PPQ);
    number[n]=0;
    draw_text_box(120,20,120,&FONT_S,number,C_WHITE,2);
    if (page == PAGE_SET) {
        for (int i=0; i<jam_set.count; ++i) label[i]='A'+jam_set.order[i];
        label[jam_set.count]=0;
        cv_begin(240,66,C_BLACK);
        cv_text(0,2,&FONT_S,jam_set.name,C_HI);
        cv_text(0,28,&FONT_S,label[0] ? label : "CHOOSE A OR B",C_WHITE);
        cv_blit(0,52);
    } else draw_pattern();
    const char *status = "";
    char ping_level[] = "ALGO: PINGS 127";
    if (page == PAGE_MIXER) {
        fmt_int(ping_level+12,jam_part_value(MIX_PINGS));
        status = ping_level;
    } else if (part_page()) {
        int k = jam_page_control(part_editor,-1);
        status = jam_control_choice(k,jam_part_value(k));
        if (page == PAGE_DRUMS && part_editor == DR_KIT && jam_kit_custom())
            status = "CUSTOM KIT";
    } else if (page == PAGE_SCALE) {
        int key=jam_sounding_key();
        status=scales[key>>4];
        draw_text_box(0,120,90,&FONT_S,pitch_names[key&15],C_WHITE,2);
    }
    if (page == PAGE_JAM) {
        label[0]='A';
        label[1]=!jam_take(0) ? '-' : jam_dirty & 1 ? '*' : '+';
        label[2]=' ';
        label[3]='B';
        label[4]=!jam_take(1) ? '-' : jam_dirty & 2 ? '*' : '+';
        label[5]=0;
        draw_text_box(0,120,92,&FONT_S,label,C_HI,1);
        status=jam_control_choice(BAND_FEEL,jam_part_value(BAND_FEEL));
    }
    if (lead_page()) {
        draw_text_box(0,120,110,&FONT_S,(jam_locks & (1u<<LEAD)) ? "LOCKED" : jam_lead_enabled() ? "LEAD ON" : "LEAD OFF",C_WHITE,1);
        draw_text_box(110,120,130,&FONT_S,status,C_HI,1);
    } else if (page == PAGE_SCALE)
        draw_text_box(94,120,146,&FONT_S,status,C_HI,0);
    else if (page == PAGE_JAM) draw_text_box(92,120,148,&FONT_S,status,C_HI,1);
    else draw_text_box(0,120,240,&FONT_S,status,C_HI,1);
    for (int i = 0; i < 4; ++i) {
        int k = part_page() ? jam_page_control(part_editor,i) : pages[page].knobs[i];
        const char *caption = "", *display = "";
        int position = 0, maximum = 0;
        if (page == PAGE_SCALE || page == PAGE_PROGRESSION) {
            int value = k == SLOT_KNOB ? edit_slot : jam_global_value(k,edit_slot);
            static const uint8_t maxima[] = {116,11,SCALE_COUNT-1,12,2,11,ROOT_CHORD,4,4};
            maximum = maxima[k];
            position = k == G_TEMPO ? value-64 : k == G_SCALE ? scale_position(value) : value;
            caption = k == SLOT_KNOB ? "SLOT" : global_labels[k];
            fmt_int(number, k == SLOT_KNOB ? value+1 : value);
            display = k == G_ROOT ? pitch_names[value] : k == G_SCALE ? scales[value]
                    : k == G_SLOT_TYPE ? slot_types[value] : k == G_QUALITY ? qualities[value]
                    : k == G_EXTENSION ? extensions[value] : number;
            if (page == PAGE_PROGRESSION && edit_slot == 4) {
                if (k == SLOT_KNOB) display = "4.3";
                if (k == G_SLOT_TYPE) { display = value ? "ON" : "OFF"; maximum = 1; }
            }
        } else if (k >= 0) {
            int value = part_page() ? jam_part_value(k) : jam_knobs[k];
            fmt_int(number, value);
            position = value;
            maximum = part_page() ? jam_part_max(k) : 127;
            caption = part_page() ? jam_control_name(k) : knobs[k];
            display = number;
            if (part_page()) {
                const char *choice = jam_control_choice(k,value);
                if (*choice) display = choice;
                position -= jam_control_min(k);
                maximum -= jam_control_min(k);
            }
        }
        draw_dial(x[i], caption, display, position, maximum);
    }
    if (show_load) {
        fmt_int(number, plat_cpu_peak());
        unsigned n = 0;
        while (number[n])
            ++n;
        number[n++] = '%';
        number[n++] = ' ';
        fmt_int(number + n, plat_xruns());
        while (number[n]) ++n;
        number[n++] = ' ';
        fmt_int(number + n, fps);
        draw_text_box(0, 212, 150, &FONT_S, "PEAK  XRUNS  FPS", C_GRAY, 0);
        draw_text_box(150, 212, 90, &FONT_S, number, C_HI, 2);
    } else
        draw_text_box(0, 212, 240, &FONT_S,
                      message[0] && plat_ms() - message_ms < 2600 ? message
                      : page == PAGE_MIXER ? "0: MUTE   127: FULL"
                      : jam_mode != JAM_LIVE && part_page() ? "EDITS: NEXT LIVE"
                      : (page == PAGE_PROGRESSION || page == PAGE_SCALE) && jam_harmony_pending()
                        ? (jam_mode == JAM_LIVE ? "EDITS: NEXT PHRASE" : "EDITS: NEXT LIVE")
                      : page == PAGE_SCALE && jam_set.harmony.scale == CUSTOM_SCALE ? "EDIT + KEY: TOGGLE NOTE"
                      : page == PAGE_SCALE ? "EDIT + 1 MAJ   2 MIN   3 DOR"
                      : jam_learn_count() >= 0 ? "PLAY 2-4  EDIT+REC: USE"
                      : page == PAGE_PINGS && part_editor == LD_TIMING ? "EDIT+REC: LEARN MOTIF"
                      : lead_page() ? "SEL: NEW  EDIT+SEL: END"
                      : page == PAGE_JAM ? "SEL: LEAD  EDIT+SEL: BAND"
                      : page == PAGE_SET ? "REC: UNDO   SAVE: STORE"
                                                                  : "REC: CAPTURE  EDIT+SEQ: SET",
                      C_HI, 1);
    unsigned leds = jam_source == 0 ? 1u : jam_source == 1 ? 4u : 0u;
    if (jam_pending >= 0 && (plat_ms() / 200u) % 2u)
        leds |= jam_pending == 0 ? 1u : 4u;
    if (jam_locks & (1u<<LEAD)) leds |= 1u<<white[6];
    const unsigned lock_key[] = {4, 6, 7};
    for (int p = 0; p < 3; ++p)
        if (jam_locks & (1u << p))
            leds |= 1u << lock_key[p];
    if (page == PAGE_SCALE) {
        unsigned mask = jam_edit_mask();
        leds = 0;
        for (int k = 0; k < NKEYS; ++k)
            if (mask & (1u << ((17 + k - jam_set.root) % 12))) leds |= 1u << k;
    }
    if (page == PAGE_DRUMS && drum_lane() >= 0) {
        leds = 0;
        int preview = jam_drum_mask(drum_lane(),1);
        for (int i=0;i<16;++i)
            if (preview & (1u<<i)) leds |= 1u<<white[i];
    }
    if (lead_page()) leds = jam_lead_enabled() ? 1u<<white[0] : 0;
    plat_leds((jam_playing ? 1u << B_PLAY : 0) | (1u << pages[page].button), leds);
}

static int panel_wire(const uint8_t *p, uint32_t n) {
    uint8_t response[2 * W_CHUNK + 12];
    int len = jam_wire(p, n, response + 1);
    if (!len)
        return 0;
    response[0] = 0xf0;
    response[len + 1] = 0xf7;
    if (response[5] == (64 | W_COMMIT) && response[9] == JAM_OK)
        ui_say("SET RECEIVED", "");
    sxw_wire(response, (unsigned)len + 2);
    return 1;
}

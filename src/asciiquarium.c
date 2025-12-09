#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <unistd.h>
#include <getopt.h>
#include <signal.h>
#include <curses.h>
#include <stdio.h>

#include "animation.h"
#include "assets.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

static const double BUBBLE_FRAME_SPEED = 0.1;

static const int DEPTH_FISH_START = 3;
static const int DEPTH_FISH_END = 20;
static const int DEPTH_SEAWEED = 21;
static const int DEPTH_CASTLE = 22;
static const int DEPTH_WATER_LINE3 = 2;
static const int DEPTH_WATER_LINE2 = 4;
static const int DEPTH_WATER_LINE1 = 6;
static const int DEPTH_WATER_LINE0 = 8;
static const int DEPTH_WATER_GAP2 = 5;
static const int DEPTH_WATER_GAP1 = 7;
static const int DEPTH_SHARK = 2;

static bool g_new_fish = true;
static bool g_new_monster = true;

typedef void (*Spawner)(Entity *dead, Animation *anim);
static Spawner *g_random_spawners = NULL;
static size_t g_random_spawner_count = 0;

static void init_random_objects(void);
static void add_environment(Animation *anim);
static void add_castle(Animation *anim);
static void add_all_seaweed(Animation *anim);
static void add_seaweed(Entity *dead, Animation *anim);
static void add_all_fish(Animation *anim);
static void add_fish(Entity *dead, Animation *anim);
static void add_new_fish(Entity *dead, Animation *anim);
static void add_old_fish(Entity *dead, Animation *anim);
static void add_fish_entity(Animation *anim, const ShapePair *pairs, size_t count);
static void fish_callback(Entity *entity, Animation *anim);
static void fish_collision(Entity *entity, Animation *anim);
static void add_splat(Animation *anim, double x, double y, double z);
static void add_bubble(Entity *fish, Animation *anim);
static void bubble_collision(Entity *entity, Animation *anim);
static void add_shark(Entity *dead, Animation *anim);
static void add_ship(Entity *dead, Animation *anim);
static void add_whale(Entity *dead, Animation *anim);
static void add_monster(Entity *dead, Animation *anim);
static void add_new_monster(Entity *dead, Animation *anim);
static void add_old_monster(Entity *dead, Animation *anim);
static void add_big_fish(Entity *dead, Animation *anim);
static void add_big_fish_1(Entity *dead, Animation *anim);
static void add_big_fish_2(Entity *dead, Animation *anim);
static void random_object(Entity *dead, Animation *anim);
static void shark_death(Entity *entity, Animation *anim);

static Entity *spawn_entity(Animation *anim, const EntitySpec *spec);
static char *dup_string(const char *src);
static char *rand_color_mask(const char *mask_template);
static char *build_color_mask(const char *mask_template);
static double rand_range(double min, double max);
static char *concat_strings(const char *a, const char *b);
static char *indent_lines(const char *text, int spaces);
static void cleanup(Animation *anim);

static void handle_signal(int sig) {
    if(sig == SIGINT) {
        endwin();
        exit(0);
    }
}

int main(int argc, char **argv) {
    bool classic_mode = false;
    int opt;
    while((opt = getopt(argc, argv, "c")) != -1) {
        if(opt == 'c') {
            classic_mode = true;
        }
    }

    if(classic_mode) {
        g_new_fish = false;
        g_new_monster = false;
    }

    srand((unsigned int)time(NULL));
    signal(SIGINT, handle_signal);

    Animation *anim = animation_create();
    if(!anim) {
        fprintf(stderr, "Failed to initialize animation.\n");
        return 1;
    }
    animation_enable_color(anim, true);
    halfdelay(1);

    init_random_objects();

    bool paused = false;
    bool running = true;

    while(running) {
        add_environment(anim);
        add_castle(anim);
        add_all_seaweed(anim);
        add_all_fish(anim);
        random_object(NULL, anim);
        animation_redraw_screen(anim);

        while(1) {
            int ch = getch();
            if(ch != ERR) { ch = tolower(ch); }
            if(ch == 'q') {
                running = false;
                break;
            } else if(ch == 'r') {
                break;
            } else if(ch == 'p') {
                paused = !paused;
            }

            if(!paused) {
                animation_animate(anim);
            }
        }

        animation_update_term_size(anim);
        animation_remove_all(anim);
    }

    cleanup(anim);
    return 0;
}

static void cleanup(Animation *anim) {
    animation_destroy(anim);
    free(g_random_spawners);
}

static Entity *spawn_entity(Animation *anim, const EntitySpec *spec) {
    Entity *entity = entity_create(spec);
    if(!entity) { return NULL; }
    animation_add_entity(anim, entity);
    return entity;
}

static double rand_range(double min, double max) {
    double scale = rand() / (double)RAND_MAX;
    return min + scale * (max - min);
}

static char *concat_strings(const char *a, const char *b) {
    size_t len_a = a ? strlen(a) : 0;
    size_t len_b = b ? strlen(b) : 0;
    char *result = malloc(len_a + len_b + 1);
    if(!result) { return NULL; }
    if(a) { memcpy(result, a, len_a); }
    if(b) { memcpy(result + len_a, b, len_b); }
    result[len_a + len_b] = '\0';
    return result;
}

static char *indent_lines(const char *text, int spaces) {
    if(!text || spaces <= 0) {
        return text ? dup_string(text) : NULL;
    }
    size_t len = strlen(text);
    size_t line_count = 1;
    for(size_t i = 0; i < len; ++i) {
        if(text[i] == '\n' && i + 1 < len) {
            line_count++;
        }
    }
    size_t extra = (size_t)spaces * line_count;
    char *result = malloc(len + extra + 1);
    if(!result) { return NULL; }
    size_t idx = 0;
    bool line_start = true;
    bool first_line = true;
    for(size_t i = 0; i < len; ++i) {
        if(line_start) {
            if(text[i] != '\n' && !first_line) {
                for(int s = 0; s < spaces; ++s) {
                    result[idx++] = ' ';
                }
            }
            line_start = false;
        }
        char ch = text[i];
        result[idx++] = ch;
        if(ch == '\n') {
            line_start = true;
            first_line = false;
        }
    }
    result[idx] = '\0';
    return result;
}
static char *dup_string(const char *src) {
    if(!src) { return NULL; }
    size_t len = strlen(src);
    char *copy = malloc(len + 1);
    if(copy) {
        memcpy(copy, src, len + 1);
    }
    return copy;
}

static char *rand_color_mask(const char *mask_template) {
    static const char colors[] = { 'c','C','r','R','y','Y','b','B','g','G','m','M' };
    if(!mask_template) { return NULL; }
    char *mask = dup_string(mask_template);
    if(!mask) { return NULL; }
    for(char digit = '1'; digit <= '9'; ++digit) {
        char color = colors[rand() % ARRAY_SIZE(colors)];
        for(size_t i = 0; mask[i]; ++i) {
            if(mask[i] == digit) {
                mask[i] = color;
            }
        }
    }
    return mask;
}

static char *build_color_mask(const char *mask_template) {
    if(!mask_template) { return NULL; }
    char *temp = dup_string(mask_template);
    if(!temp) { return NULL; }
    for(char *c = temp; *c; ++c) {
        if(*c == '4') {
            *c = 'W';
        }
    }
    char *result = rand_color_mask(temp);
    free(temp);
    return result;
}

static const char *WATER_SEGMENTS[] = {
"~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~\n",
"^^^^ ^^^  ^^^   ^^^    ^^^^      \n",
"^^^^      ^^^^     ^^^    ^^     \n",
"^^      ^^^^      ^^^    ^^^^^^  \n"
};

static void add_environment(Animation *anim) {
    for(int i = 0; i < 4; ++i) {
        const char *segment = WATER_SEGMENTS[i];
        size_t seg_len = strcspn(segment, "\n");
        if(seg_len == 0) { continue; }

        int target_width = animation_width(anim);
        if(target_width <= 0) {
            target_width = (int)seg_len;
        }
        size_t buffer_size = (size_t)target_width + 1;
        char *buffer = malloc(buffer_size);
        if(!buffer) { continue; }
        size_t written = 0;
        while(written < (size_t)target_width) {
            size_t remaining = (size_t)target_width - written;
            size_t copy = seg_len < remaining ? seg_len : remaining;
            memcpy(buffer + written, segment, copy);
            written += copy;
        }
        buffer[target_width] = '\0';

        int depth = 0;
        switch(i) {
            case 0: depth = DEPTH_WATER_LINE0; break;
            case 1: depth = DEPTH_WATER_LINE1; break;
            case 2: depth = DEPTH_WATER_LINE2; break;
            case 3: depth = DEPTH_WATER_LINE3; break;
        }

        EntitySpec spec = {
            .type = "waterline",
            .shape_frames = (const char*[]){ buffer },
            .shape_frame_count = 1,
            .default_color = "cyan",
            .position = { 0, i + 5, depth },
            .has_position = true,
            .physical = true,
            .depth = DEPTH_CASTLE,
            .has_depth = true,
        };
        spawn_entity(anim, &spec);
        free(buffer);
    }
}

static void add_castle(Animation *anim) {
    static const char *castle_shape =
"               T~~\n"
"               |\n"
"              /^\\\n"
"             /   \\\n"
" _   _   _  /     \\  _   _   _\n"
"[ ]_[ ]_[ ]/ _   _ \\[ ]_[ ]_[ ]\n"
"|_=__-_ =_|_[ ]_[ ]_|_=-___-__|\n"
" | _- =  | =_ = _    |= _=   |\n"
" |= -[]  |- = _ =    |_-=_[] |\n"
" | =_    |= - ___    | =_ =  |\n"
" |=  []- |-  /| |\\   |=_ =[] |\n"
" |- =_   | =| | | |  |- = -  |\n"
" |_______|__|_|_|_|__|_______|\n";

    static const char *castle_mask =
"                RR\n"
"\n"
"              yyy\n"
"             y   y\n"
"            y     y\n"
"           y       y\n"
"\n\n\n\n\n"
"              yyy\n"
"             yy yy\n"
"            y y y y\n"
"            yyyyyyy\n";

    EntitySpec spec = {
        .type = "castle",
        .shape_frames = (const char*[]){ castle_shape },
        .shape_frame_count = 1,
        .color_frames = (const char*[]){ castle_mask },
        .color_frame_count = 1,
        .position = { animation_width(anim) - 32, animation_height(anim) - 13, DEPTH_CASTLE },
        .has_position = true,
        .default_color = "gray",
    };
    spawn_entity(anim, &spec);
}

static void add_all_seaweed(Animation *anim) {
    int count = animation_width(anim) / 15;
    for(int i = 0; i < count; ++i) {
        add_seaweed(NULL, anim);
    }
}

static void add_seaweed(Entity *dead, Animation *anim) {
    (void)dead;
    int height = rand() % 4 + 3;
    size_t max_len = (size_t)height * 4 + 1;
    char *left_buf = calloc(1, max_len);
    char *right_buf = calloc(1, max_len);
    if(!left_buf || !right_buf) {
        free(left_buf);
        free(right_buf);
        return;
    }

    size_t left_len = 0;
    size_t right_len = 0;
    for(int i = 1; i <= height; ++i) {
        if(i % 2 == 1) {
            left_len += snprintf(left_buf + left_len, max_len - left_len, "(\n");
            right_len += snprintf(right_buf + right_len, max_len - right_len, " )\n");
        } else {
            left_len += snprintf(left_buf + left_len, max_len - left_len, " )\n");
            right_len += snprintf(right_buf + right_len, max_len - right_len, "(\n");
        }
    }

    const char *frames[] = { left_buf, right_buf };
    int x = rand() % (animation_width(anim) - 2) + 1;
    int y = animation_height(anim) - height;
    double speed = rand_range(0.25, 0.30);

    EntitySpec spec = {
        .name = NULL,
        .type = "seaweed",
        .shape_frames = frames,
        .shape_frame_count = 2,
        .position = { x, y, DEPTH_SEAWEED },
        .has_position = true,
        .callback_args = { 0, 0, 0, speed },
        .has_callback_args = true,
        .die_time = time(NULL) + rand() % (4 * 60) + (8 * 60),
        .has_die_time = true,
        .death_cb = add_seaweed,
        .default_color = "green",
    };

    spawn_entity(anim, &spec);
    free(left_buf);
    free(right_buf);
}

static void add_bubble(Entity *fish, Animation *anim) {
    double bubble_x = 0;
    double bubble_y = 0;
    double bubble_z = 0;
    entity_get_position(fish, &bubble_x, &bubble_y, &bubble_z);

    double *cb = entity_callback_args(fish);
    int width = entity_width(fish);
    int height = entity_height(fish);

    if(cb && cb[0] > 0) {
        bubble_x += width;
    }
    bubble_y += height / 2;
    bubble_z -= 1;

    static const char *bubble_frames[] = { ".", "o", "O", "O", "O" };

    EntitySpec spec = {
        .type = "bubble",
        .shape_frames = bubble_frames,
        .shape_frame_count = ARRAY_SIZE(bubble_frames),
        .position = { bubble_x, bubble_y, bubble_z },
        .has_position = true,
        .callback_args = { 0, -1, 0, BUBBLE_FRAME_SPEED },
        .has_callback_args = true,
        .die_offscreen = true,
        .physical = true,
        .collision_handler = bubble_collision,
        .default_color = "cyan",
    };
    spawn_entity(anim, &spec);
}

static void bubble_collision(Entity *entity, Animation *anim) {
    (void)anim;
    Entity **collisions = entity_collisions(entity);
    size_t count = entity_collision_count(entity);
    for(size_t i = 0; i < count; ++i) {
        if(strcmp(entity_type(collisions[i]), "waterline") == 0) {
            entity_kill(entity);
            break;
        }
    }
}

static void add_all_fish(Animation *anim) {
    int screen = (animation_height(anim) - 9) * animation_width(anim);
    int count = screen / 350;
    for(int i = 0; i < count; ++i) {
        add_fish(NULL, anim);
    }
}

static void add_fish(Entity *dead, Animation *anim) {
    (void)dead;
    if(g_new_fish && (rand() % 12) > 8) {
        add_new_fish(NULL, anim);
    } else {
        add_old_fish(NULL, anim);
    }
}

static void add_new_fish(Entity *dead, Animation *anim) {
    (void)dead;
    add_fish_entity(anim, NEW_FISHES, ARRAY_SIZE(NEW_FISHES));
}

static void add_old_fish(Entity *dead, Animation *anim) {
    (void)dead;
    add_fish_entity(anim, OLD_FISHES, ARRAY_SIZE(OLD_FISHES));
}

static void add_fish_entity(Animation *anim, const ShapePair *pairs, size_t count) {
    if(!pairs || count == 0) { return; }
    size_t fish_index = rand() % count;
    const ShapePair *pair = &pairs[fish_index];

    double speed = rand_range(0.25, 2.25);
    if(fish_index % 2 == 1) {
        speed *= -1.0;
    }

    int depth = rand() % (DEPTH_FISH_END - DEPTH_FISH_START) + DEPTH_FISH_START;

    char *color_mask = build_color_mask(pair->mask);

    const char *shape_frames[] = { pair->shape };
    const char *mask_frames[] = { color_mask };

    EntitySpec spec = {
        .type = "fish",
        .shape_frames = shape_frames,
        .shape_frame_count = 1,
        .color_frames = mask_frames,
        .color_frame_count = color_mask ? 1 : 0,
        .position = { 0, 0, depth },
        .has_position = true,
        .auto_trans = true,
        .callback = fish_callback,
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .die_offscreen = true,
        .death_cb = add_fish,
        .physical = true,
        .collision_handler = fish_collision,
    };

    Entity *entity = spawn_entity(anim, &spec);
    if(color_mask) { free(color_mask); }
    if(!entity) { return; }

    int max_height = 9;
    int available = animation_height(anim) - entity_height(entity);
    int y = max_height;
    if(available > max_height) {
        y = rand() % (available - max_height) + max_height;
    }
    double x;
    if(fish_index % 2 == 1) {
        x = animation_width(anim) - 2;
    } else {
        x = 1 - entity_width(entity);
    }
    entity_set_position(entity, x, y, depth);
}

static void fish_callback(Entity *entity, Animation *anim) {
    if(rand() % 100 > 97) {
        add_bubble(entity, anim);
    }
    entity_move_default(entity, anim);
}

static void fish_collision(Entity *entity, Animation *anim) {
    Entity **cols = entity_collisions(entity);
    size_t count = entity_collision_count(entity);
    for(size_t i = 0; i < count; ++i) {
        Entity *other = cols[i];
        if(strcmp(entity_type(other), "teeth") == 0 && entity_height(entity) <= 5) {
            double x, y, z;
            entity_get_position(other, &x, &y, &z);
            add_splat(anim, x, y, z);
            entity_kill(entity);
            break;
        }
    }
}

static void add_splat(Animation *anim, double x, double y, double z) {
    static const char *frames[] = {
"\n\n   .\n  ***\n   '\n\n",
 "\n\n \",*;`\n \"*,**\n *\"'~'\n\n",
"\n  , ,\n \" \",\"'\n *\" *'\"\n  \" ; .\n\n",
"* ' , ' `\n' ` * . '\n ' `' \",'\n* ' \" * .\n\" * ', '\n",
    };
    EntitySpec spec = {
        .type = "splat",
        .shape_frames = frames,
        .shape_frame_count = ARRAY_SIZE(frames),
        .position = { x - 4, y - 2, z - 2 },
        .has_position = true,
        .callback_args = { 0, 0, 0, 0.25 },
        .has_callback_args = true,
        .die_frame = 15,
        .has_die_frame = true,
        .transparent = ' ',
        .default_color = "red",
    };
    spawn_entity(anim, &spec);
}

static void add_shark(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -2.0 : 2.0;
    double x = dir ? animation_width(anim) - 2 : -53.0;
    double teeth_x = dir ? x + 9.0 : -9.0;
    int max_offset = animation_height(anim) - (10 + 9);
    if(max_offset < 1) { max_offset = 1; }
    double y = rand() % max_offset + 9;
    double teeth_y = y + 7.0;

    const char *teeth_shape[] = { "*" };
    EntitySpec teeth_spec = {
        .type = "teeth",
        .shape_frames = teeth_shape,
        .shape_frame_count = 1,
        .position = { teeth_x, teeth_y, DEPTH_SHARK + 1 },
        .has_position = true,
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .physical = true,
        .die_offscreen = true,
        .depth = DEPTH_FISH_END - DEPTH_FISH_START,
        .has_depth = true,
        .default_color = "white",
    };
    spawn_entity(anim, &teeth_spec);

    const char *shape_frames[] = { SHARK_SHAPES[dir] };
    const char *mask_frames[] = { SHARK_MASKS[dir] };
    EntitySpec shark_spec = {
        .type = "shark",
        .shape_frames = shape_frames,
        .shape_frame_count = 1,
        .color_frames = mask_frames,
        .color_frame_count = 1,
        .position = { x, y, DEPTH_SHARK },
        .has_position = true,
        .default_color = "cyan",
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = shark_death,
        .physical = true,
    };
    spawn_entity(anim, &shark_spec);
}

static void add_ship(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -1.0 : 1.0;
    double x = dir ? animation_width(anim) - 2 : -24.0;
    const char *shape_frames[] = { SHIP_SHAPES[dir] };
    const char *mask_frames[] = { SHIP_MASKS[dir] };
    EntitySpec spec = {
        .type = "ship",
        .shape_frames = shape_frames,
        .shape_frame_count = 1,
        .color_frames = mask_frames,
        .color_frame_count = 1,
        .position = { x, 0, DEPTH_WATER_GAP1 },
        .has_position = true,
        .default_color = "white",
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = random_object,
    };
    spawn_entity(anim, &spec);
}

static void add_whale(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -1.0 : 1.0;
    double x = dir ? animation_width(anim) - 2 : -18.0;
    int spout_align = dir ? 1 : 11;

    size_t water_spout_count = ARRAY_SIZE(WATER_SPOUT_FRAMES);
    size_t frame_count = 5 + water_spout_count;
    const char **shape_frames = calloc(frame_count, sizeof(char*));
    const char **mask_frames = calloc(frame_count, sizeof(char*));
    if(!shape_frames || !mask_frames) {
        free(shape_frames);
        free(mask_frames);
        return;
    }

    bool ok = true;
    const char *base = WHALE_BASE_SHAPES[dir];
    const char *mask = WHALE_BASE_MASKS[dir];
    size_t idx = 0;
    for(int i = 0; i < 5 && ok; ++i) {
        char *frame = concat_strings("\n\n\n", base);
        if(!frame) {
            ok = false;
            break;
        }
        shape_frames[idx] = frame;
        mask_frames[idx] = mask;
        idx++;
    }
    for(size_t i = 0; i < water_spout_count && ok; ++i) {
        char *indented = indent_lines(WATER_SPOUT_FRAMES[i], spout_align);
        char *frame = concat_strings(indented ? indented : "", base);
        free(indented);
        if(!frame) {
            ok = false;
            break;
        }
        shape_frames[idx] = frame;
        mask_frames[idx] = mask;
        idx++;
    }

    if(ok) {
        EntitySpec spec = {
            .type = "whale",
            .shape_frames = shape_frames,
            .shape_frame_count = frame_count,
            .color_frames = mask_frames,
            .color_frame_count = frame_count,
            .position = { x, 0, DEPTH_WATER_GAP2 },
            .has_position = true,
            .default_color = "white",
            .callback_args = { speed, 0, 0, 1.0 },
            .has_callback_args = true,
            .auto_trans = true,
            .die_offscreen = true,
            .death_cb = random_object,
        };
        spawn_entity(anim, &spec);
    }

    for(size_t i = 0; i < frame_count; ++i) {
        free((void *)shape_frames[i]);
    }
    free(shape_frames);
    free(mask_frames);
}

static void add_monster(Entity *dead, Animation *anim) {
    (void)dead;
    if(g_new_monster && rand() % 2) {
        add_new_monster(NULL, anim);
    } else {
        add_old_monster(NULL, anim);
    }
}

static void add_new_monster(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -2.0 : 2.0;
    double x = dir ? animation_width(anim) - 2 : -54.0;

    const char *const *shape_frames = NEW_MONSTER_SHAPES[dir];
    const char *mask = NEW_MONSTER_MASKS[dir];
    const char *mask_frames[] = { mask, mask };

    EntitySpec spec = {
        .type = "monster",
        .shape_frames = shape_frames,
        .shape_frame_count = 2,
        .color_frames = mask_frames,
        .color_frame_count = 2,
        .position = { x, 2, DEPTH_WATER_GAP2 },
        .has_position = true,
        .default_color = "green",
        .callback_args = { speed, 0, 0, 0.25 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = random_object,
    };
    spawn_entity(anim, &spec);
}

static void add_old_monster(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -2.0 : 2.0;
    double x = dir ? animation_width(anim) - 2 : -64.0;

    const char *const *shape_frames = OLD_MONSTER_SHAPES[dir];
    const char *mask = OLD_MONSTER_MASKS[dir];
    const char *mask_frames[] = { mask };

    EntitySpec spec = {
        .type = "monster",
        .shape_frames = shape_frames,
        .shape_frame_count = 4,
        .color_frames = mask_frames,
        .color_frame_count = 1,
        .position = { x, 2, DEPTH_WATER_GAP2 },
        .has_position = true,
        .default_color = "green",
        .callback_args = { speed, 0, 0, 0.25 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = random_object,
    };
    spawn_entity(anim, &spec);
}

static void add_big_fish(Entity *dead, Animation *anim) {
    (void)dead;
    if(rand() % 2) {
        add_big_fish_1(NULL, anim);
    } else {
        add_big_fish_2(NULL, anim);
    }
}

static void add_big_fish_1(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -3.0 : 3.0;
    double x = dir ? animation_width(anim) - 1 : -34.0;
    int max_height = 9;
    int min_height = animation_height(anim) - 15;
    if(min_height <= max_height) { min_height = max_height + 1; }
    double y = rand() % (min_height - max_height) + max_height;

    const char *shape = BIG_FISH1_SHAPES[dir];
    char *mask = build_color_mask(BIG_FISH1_MASKS[dir]);
    const char *shape_frames[] = { shape };
    const char *mask_frames[] = { mask };

    EntitySpec spec = {
        .type = "bigfish",
        .shape_frames = shape_frames,
        .shape_frame_count = 1,
        .color_frames = mask ? mask_frames : NULL,
        .color_frame_count = mask ? 1 : 0,
        .position = { x, y, DEPTH_SHARK },
        .has_position = true,
        .default_color = "yellow",
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = random_object,
    };
    spawn_entity(anim, &spec);
    free(mask);
}

static void add_big_fish_2(Entity *dead, Animation *anim) {
    (void)dead;
    if(!anim) { return; }
    int dir = rand() % 2;
    double speed = dir ? -2.5 : 2.5;
    double x = dir ? animation_width(anim) - 1 : -33.0;
    int max_height = 9;
    int min_height = animation_height(anim) - 14;
    if(min_height <= max_height) { min_height = max_height + 1; }
    double y = rand() % (min_height - max_height) + max_height;

    const char *shape = BIG_FISH2_SHAPES[dir];
    char *mask = build_color_mask(BIG_FISH2_MASKS[dir]);
    const char *shape_frames[] = { shape };
    const char *mask_frames[] = { mask };

    EntitySpec spec = {
        .type = "bigfish",
        .shape_frames = shape_frames,
        .shape_frame_count = 1,
        .color_frames = mask ? mask_frames : NULL,
        .color_frame_count = mask ? 1 : 0,
        .position = { x, y, DEPTH_SHARK },
        .has_position = true,
        .default_color = "yellow",
        .callback_args = { speed, 0, 0, 0 },
        .has_callback_args = true,
        .auto_trans = true,
        .die_offscreen = true,
        .death_cb = random_object,
    };
    spawn_entity(anim, &spec);
    free(mask);
}

static void shark_death(Entity *entity, Animation *anim) {
    if(!anim) { return; }
    EntityArray teeth = animation_get_entities_of_type(anim, "teeth");
    for(size_t i = 0; i < teeth.count; ++i) {
        animation_delete_entity(anim, teeth.items[i]);
    }
    animation_free_entity_array(&teeth);
    random_object(entity, anim);
}

static void random_object(Entity *dead, Animation *anim) {
    (void)dead;
    if(g_random_spawner_count == 0) { return; }
    size_t index = rand() % g_random_spawner_count;
    g_random_spawners[index](dead, anim);
}

static void init_random_objects(void) {
    static Spawner spawners[] = {
        add_ship,
        add_whale,
        add_monster,
        add_big_fish,
        add_shark,
    };
    g_random_spawner_count = ARRAY_SIZE(spawners);
    g_random_spawners = malloc(sizeof(spawners));
    if(g_random_spawners) {
        memcpy(g_random_spawners, spawners, sizeof(spawners));
    }
}

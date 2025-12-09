#include "animation.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <ctype.h>

struct Animation {
    WINDOW *win;
    int width;
    int height;
    bool color_enabled;
    chtype color_pairs[256];

    Entity **entities;
    size_t entity_count;
    size_t entity_capacity;

    Entity **delete_queue;
    size_t delete_count;
    size_t delete_capacity;

    bool should_exit;
};

static void init_color_pairs(Animation *anim);
static void ensure_entity_capacity(Animation *anim, size_t needed);
static void ensure_delete_capacity(Animation *anim, size_t needed);
static void run_callbacks(Animation *anim);
static void clear_collisions(Animation *anim);
static void detect_collisions(Animation *anim);
static void run_collision_handlers(Animation *anim);
static void drain_delete_queue(Animation *anim);
static bool entity_offscreen(const Entity *entity, const Animation *anim);
static int compare_entities_by_depth(const void *a, const void *b);
static chtype color_attr(const Animation *anim, char color_id, unsigned char extra_attr);
static void render(Animation *anim);

static void update_term_size(Animation *anim) {
    if(!anim || !anim->win) { return; }
    getmaxyx(anim->win, anim->height, anim->width);
}

Animation *animation_create(void) {
    Animation *anim = calloc(1, sizeof(Animation));
    if(!anim) { return NULL; }
    anim->win = initscr();
    if(!anim->win) {
        free(anim);
        return NULL;
    }
    noecho();
    curs_set(0);
    keypad(anim->win, TRUE);
    nodelay(anim->win, TRUE);
    update_term_size(anim);
    return anim;
}

void animation_destroy(Animation *anim) {
    if(!anim) { return; }
    animation_remove_all(anim);
    if(anim->win) {
        endwin();
    }
    free(anim->entities);
    free(anim->delete_queue);
    free(anim);
}

static void init_color_pairs(Animation *anim) {
    if(!anim) { return; }
    static const struct { char id; short color; } colors[] = {
        {'w', COLOR_WHITE}, {'h', COLOR_WHITE},
        {'r', COLOR_RED}, {'g', COLOR_GREEN}, {'b', COLOR_BLUE},
        {'c', COLOR_CYAN}, {'m', COLOR_MAGENTA}, {'y', COLOR_YELLOW}, {'k', COLOR_BLACK}
    };
    short bg = COLOR_BLACK;
    short pair_id = 1;
    for(size_t i = 0; i < sizeof(colors)/sizeof(colors[0]); ++i) {
        init_pair(pair_id, colors[i].color, bg);
        anim->color_pairs[(unsigned char)colors[i].id] = COLOR_PAIR(pair_id);
        pair_id++;
    }
}

void animation_enable_color(Animation *anim, bool enable) {
    if(!anim) { return; }
    if(enable && !anim->color_enabled) {
        if(has_colors()) {
            start_color();
            init_color_pairs(anim);
            anim->color_enabled = true;
            wbkgd(anim->win, anim->color_pairs[(unsigned char)'k']);
        }
    } else if(!enable) {
        anim->color_enabled = false;
    }
}

bool animation_color_enabled(const Animation *anim) {
    return anim ? anim->color_enabled : false;
}

int animation_width(const Animation *anim) {
    return anim ? anim->width : 0;
}

int animation_height(const Animation *anim) {
    return anim ? anim->height : 0;
}

void animation_update_term_size(Animation *anim) {
    if(!anim) { return; }
    endwin();
    refresh();
    update_term_size(anim);
}

static void ensure_entity_capacity(Animation *anim, size_t needed) {
    if(anim->entity_capacity >= needed) { return; }
    size_t new_cap = anim->entity_capacity ? anim->entity_capacity * 2 : 32;
    while(new_cap < needed) { new_cap *= 2; }
    Entity **items = realloc(anim->entities, new_cap * sizeof(Entity*));
    if(!items) { return; }
    anim->entities = items;
    anim->entity_capacity = new_cap;
}

static void ensure_delete_capacity(Animation *anim, size_t needed) {
    if(anim->delete_capacity >= needed) { return; }
    size_t new_cap = anim->delete_capacity ? anim->delete_capacity * 2 : 16;
    while(new_cap < needed) { new_cap *= 2; }
    Entity **items = realloc(anim->delete_queue, new_cap * sizeof(Entity*));
    if(!items) { return; }
    anim->delete_queue = items;
    anim->delete_capacity = new_cap;
}

void animation_add_entity(Animation *anim, Entity *entity) {
    if(!anim || !entity) { return; }
    ensure_entity_capacity(anim, anim->entity_count + 1);
    if(anim->entity_capacity < anim->entity_count + 1) { return; }
    anim->entities[anim->entity_count++] = entity;
    entity_clear_removal_flag(entity);
    entity_set_animation(entity, anim);
}

void animation_delete_entity(Animation *anim, Entity *entity) {
    if(!anim || !entity || entity_marked_for_removal(entity)) { return; }
    ensure_delete_capacity(anim, anim->delete_count + 1);
    if(anim->delete_capacity < anim->delete_count + 1) { return; }
    entity_mark_for_removal(entity);
    anim->delete_queue[anim->delete_count++] = entity;
}

void animation_remove_all(Animation *anim) {
    if(!anim) { return; }
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(ent) {
            EntityDeathCallback death_cb = entity_death_callback(ent);
            if(death_cb) {
                death_cb(ent, anim);
            }
            entity_destroy(ent);
        }
    }
    anim->entity_count = 0;
    anim->delete_count = 0;
}

static void drain_delete_queue(Animation *anim) {
    if(!anim) { return; }
    for(size_t i = 0; i < anim->delete_count; ++i) {
        Entity *entity = anim->delete_queue[i];
        if(!entity) { continue; }
        for(size_t j = 0; j < anim->entity_count; ++j) {
            if(anim->entities[j] == entity) {
                anim->entities[j] = anim->entities[anim->entity_count - 1];
                anim->entity_count--;
                break;
            }
        }
        EntityDeathCallback death_cb = entity_death_callback(entity);
        if(death_cb) {
            death_cb(entity, anim);
        }
        entity_destroy(entity);
    }
    anim->delete_count = 0;
}

EntityArray animation_get_entities_of_type(Animation *anim, const char *type) {
    EntityArray arr = {0};
    if(!anim || !type) { return arr; }
    size_t count = 0;
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(ent && !entity_marked_for_removal(ent) && strcmp(entity_type(ent), type) == 0) {
            count++;
        }
    }
    if(count == 0) { return arr; }
    arr.items = calloc(count, sizeof(Entity*));
    if(!arr.items) { return arr; }
    arr.count = count;
    size_t idx = 0;
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(ent && !entity_marked_for_removal(ent) && strcmp(entity_type(ent), type) == 0) {
            arr.items[idx++] = ent;
        }
    }
    return arr;
}

void animation_free_entity_array(EntityArray *arr) {
    if(!arr) { return; }
    free(arr->items);
    arr->items = NULL;
    arr->count = 0;
}

void animation_redraw_screen(Animation *anim) {
    if(!anim || !anim->win) { return; }
    werase(anim->win);
    render(anim);
}

static bool entity_offscreen(const Entity *entity, const Animation *anim) {
    if(!entity || !anim) { return false; }
    double x = 0, y = 0;
    entity_get_position(entity, &x, &y, NULL);
    if(x >= anim->width || y >= anim->height) { return true; }
    if(x < (0 - entity_width(entity)) || y < (0 - entity_height(entity))) { return true; }
    return false;
}

static void run_callbacks(Animation *anim) {
    double now = (double)time(NULL);
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(!ent || entity_marked_for_removal(ent)) { continue; }

        if(entity_die_time_reached(ent, now)) {
            animation_delete_entity(anim, ent);
            continue;
        }

        if(entity_die_frame_active(ent)) {
            if(entity_consume_die_frame(ent)) {
                animation_delete_entity(anim, ent);
                continue;
            }
        }

        if(entity_die_offscreen(ent) && entity_offscreen(ent, anim)) {
            animation_delete_entity(anim, ent);
            continue;
        }

        EntityCallback cb = entity_callback(ent);
        if(cb) {
            cb(ent, anim);
        }
    }
}

static void clear_collisions(Animation *anim) {
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(!ent || entity_marked_for_removal(ent)) { continue; }
        entity_clear_collisions(ent);
    }
}

static void detect_collisions(Animation *anim) {
    clear_collisions(anim);
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *a = anim->entities[i];
        if(!a || entity_marked_for_removal(a) || !entity_is_physical(a)) { continue; }
        double ax, ay, az;
        entity_get_position(a, &ax, &ay, &az);
        double aw = entity_width(a);
        double ah = entity_height(a);
        double ad = entity_depth(a);

        for(size_t j = i + 1; j < anim->entity_count; ++j) {
            Entity *b = anim->entities[j];
            if(!b || entity_marked_for_removal(b) || !entity_is_physical(b)) { continue; }
            double bx, by, bz;
            entity_get_position(b, &bx, &by, &bz);
            double bw = entity_width(b);
            double bh = entity_height(b);
            double bd = entity_depth(b);

            bool overlap_x = (ax <= bx && bx < ax + aw) || (bx <= ax && ax < bx + bw);
            bool overlap_y = (ay <= by && by < ay + ah) || (by <= ay && ay < by + bh);
            bool overlap_z = (az <= bz && bz < az + ad) || (bz <= az && az < bz + bd);

            if(overlap_x && overlap_y && overlap_z) {
                entity_add_collision(a, b);
                entity_add_collision(b, a);
            }
        }
    }
}

static void run_collision_handlers(Animation *anim) {
    for(size_t i = 0; i < anim->entity_count; ++i) {
        Entity *ent = anim->entities[i];
        if(!ent || entity_marked_for_removal(ent)) { continue; }
        EntityCollisionHandler handler = entity_collision_handler(ent);
        if(handler && entity_collision_count(ent) > 0) {
            handler(ent, anim);
        }
        entity_clear_collisions(ent);
    }
}

static int compare_entities_by_depth(const void *a, const void *b) {
    const Entity *ea = *(const Entity **)a;
    const Entity *eb = *(const Entity **)b;
    double za = 0, zb = 0;
    entity_get_position(ea, NULL, NULL, &za);
    entity_get_position(eb, NULL, NULL, &zb);
    if(zb > za) { return 1; }
    if(zb < za) { return -1; }
    return 0;
}

static chtype color_attr(const Animation *anim, char color_id, unsigned char extra_attr) {
    if(!anim || !anim->color_enabled) { return extra_attr; }
    chtype color = anim->color_pairs[(unsigned char)tolower((unsigned char)color_id)];
    if(color == 0) { color = anim->color_pairs[(unsigned char)'w']; }
    chtype attr = extra_attr;
    if(tolower((unsigned char)color_id) == 'h') {
        attr |= A_DIM;
    }
    return color | attr;
}

static void draw_entity(Animation *anim, Entity *entity) {
    if(!anim || !entity) { return; }
    int frame_index = entity_current_frame(entity);
    int rows = entity_frame_row_count(entity, frame_index);
    double base_x, base_y;
    entity_get_position(entity, &base_x, &base_y, NULL);
    int width = anim->width;
    int height = anim->height;

    for(int row = 0; row < rows; ++row) {
        FrameRowView view;
        if(!entity_frame_row_view(entity, frame_index, row, &view)) { continue; }
        double y = base_y + row;
        int iy = (int)floor(y + 0.0001);
        if(iy < 0 || iy >= height) { continue; }
        for(int col = 0; col < view.length; ++col) {
            char glyph = view.glyphs[col];
            if(glyph == entity_transparent(entity)) { continue; }
            double x = base_x + col;
            int ix = (int)floor(x + 0.0001);
            if(ix < 0 || ix >= width) { continue; }
            chtype attr = color_attr(anim, view.colors[col], view.attrs[col]);
            if(attr) { wattron(anim->win, attr); }
            mvwaddch(anim->win, iy, ix, glyph);
            if(attr) { wattroff(anim->win, attr); }
        }
    }
}

static void render(Animation *anim) {
    if(!anim || !anim->win) { return; }
    werase(anim->win);
    if(anim->entity_count == 0) {
        wrefresh(anim->win);
        return;
    }
    Entity **ordered = malloc(anim->entity_count * sizeof(Entity*));
    if(!ordered) { return; }
    memcpy(ordered, anim->entities, anim->entity_count * sizeof(Entity*));
    qsort(ordered, anim->entity_count, sizeof(Entity*), compare_entities_by_depth);
    for(size_t i = 0; i < anim->entity_count; ++i) {
        draw_entity(anim, ordered[i]);
    }
    free(ordered);
    wmove(anim->win, anim->height - 1, anim->width - 1);
    wrefresh(anim->win);
}

void animation_animate(Animation *anim) {
    if(!anim) { return; }
    run_callbacks(anim);
    detect_collisions(anim);
    run_collision_handlers(anim);
    drain_delete_queue(anim);
    render(anim);
}

void animation_request_exit(Animation *anim) {
    if(anim) { anim->should_exit = true; }
}

bool animation_should_exit(const Animation *anim) {
    return anim ? anim->should_exit : false;
}

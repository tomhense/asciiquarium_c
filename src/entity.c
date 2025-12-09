#include "entity.h"
#include "animation.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>
#include <time.h>
#include <curses.h>

#ifndef MIN
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#endif

#ifndef MAX
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#endif

typedef struct {
    int length;
    char *glyphs;
    char *colors;
    chtype *attrs;
} FrameRow;

typedef struct {
    int row_count;
    FrameRow *rows;
} SpriteFrame;

struct Entity {
    char *name;
    char *type;
    SpriteFrame *frames;
    size_t frame_count;
    double frame_cursor;
    int current_frame;

    double x;
    double y;
    double z;

    int width;
    int height;
    int depth;

    bool wrap;
    bool physical;
    bool die_offscreen_flag;
    int die_frame_counter;
    bool has_die_frame;
    double die_time_epoch;
    bool has_die_time;

    EntityCallback callback;
    double callback_args[4];
    bool has_callback_args;

    EntityCollisionHandler collision_handler;
    EntityDeathCallback death_cb;

    Entity **collisions;
    size_t collision_count;
    size_t collision_capacity;

    char transparent;
    char default_color;

    bool marked_for_removal;

    Animation *animation;
};

static char *dup_string(const char *src) {
    if(!src) { return NULL; }
    size_t len = strlen(src);
    char *copy = malloc(len + 1);
    if(copy) {
        memcpy(copy, src, len + 1);
    }
    return copy;
}

static const char *skip_leading_newline(const char *text) {
    if(text && text[0] == '\n') {
        return text + 1;
    }
    return text;
}

static int color_id_from_name(const char *name) {
    if(!name) { return 'w'; }
    if(strlen(name) == 1) {
        return tolower((unsigned char)name[0]);
    }
    struct { const char *name; char id; } table[] = {
        {"black", 'k'}, {"white", 'w'}, {"gray", 'h'}, {"grey", 'h'},
        {"red", 'r'}, {"green", 'g'}, {"blue", 'b'},
        {"cyan", 'c'}, {"magenta", 'm'}, {"yellow", 'y'}
    };
    for(size_t i = 0; i < sizeof(table)/sizeof(table[0]); ++i) {
        if(strcasecmp(name, table[i].name) == 0) {
            return table[i].id;
        }
    }
    return 'w';
}

static void free_frame(SpriteFrame *frame) {
    if(!frame || !frame->rows) { return; }
    for(int i = 0; i < frame->row_count; ++i) {
        free(frame->rows[i].glyphs);
        free(frame->rows[i].colors);
        free(frame->rows[i].attrs);
    }
    free(frame->rows);
    frame->rows = NULL;
    frame->row_count = 0;
}

static void free_frames(SpriteFrame *frames, size_t count) {
    if(!frames) { return; }
    for(size_t i = 0; i < count; ++i) {
        free_frame(&frames[i]);
    }
    free(frames);
}

static void ensure_collision_capacity(Entity *entity, size_t needed) {
    if(entity->collision_capacity >= needed) { return; }
    size_t new_cap = entity->collision_capacity ? entity->collision_capacity * 2 : 4;
    while(new_cap < needed) { new_cap *= 2; }
    Entity **new_items = realloc(entity->collisions, new_cap * sizeof(Entity*));
    if(!new_items) { return; }
    entity->collisions = new_items;
    entity->collision_capacity = new_cap;
}

static void parse_frame(const char *text, SpriteFrame *frame, bool auto_trans, char transparent, int *max_width) {
    const char *cursor = skip_leading_newline(text);
    int rows_alloc = 0;
    FrameRow *rows = NULL;
    int max_w = *max_width;

    while(cursor && *cursor) {
        const char *line_end = strchr(cursor, '\n');
        size_t len = line_end ? (size_t)(line_end - cursor) : strlen(cursor);

        FrameRow row = {0};
        row.length = (int)len;
        row.glyphs = calloc(len, sizeof(char));
        row.colors = calloc(len, sizeof(char));
        row.attrs = calloc(len, sizeof(chtype));
        if(!row.glyphs || !row.colors || !row.attrs) {
            free(row.glyphs); free(row.colors); free(row.attrs);
            break;
        }

        for(size_t i = 0; i < len; ++i) {
            row.glyphs[i] = cursor[i];
            row.colors[i] = 0;
            row.attrs[i] = 0;
        }

        if(auto_trans) {
            size_t i = 0;
            while(i < len && isspace((unsigned char)row.glyphs[i])) {
                row.glyphs[i] = transparent;
                ++i;
            }
        }

        if(row.length > max_w) { max_w = row.length; }

        FrameRow *tmp = realloc(rows, (rows_alloc + 1) * sizeof(FrameRow));
        if(!tmp) {
            free(row.glyphs); free(row.colors); free(row.attrs);
            break;
        }
        rows = tmp;
        rows[rows_alloc++] = row;

        if(!line_end) { break; }
        cursor = line_end + 1;
    }

    frame->row_count = rows_alloc;
    frame->rows = rows;
    *max_width = max_w;
}

static SpriteFrame *build_frames(const char *const *texts, size_t count, bool auto_trans, char transparent, int *max_width, int *max_height) {
    if(count == 0) { return NULL; }
    SpriteFrame *frames = calloc(count, sizeof(SpriteFrame));
    if(!frames) { return NULL; }
    int width = 0;
    int height = 0;
    for(size_t i = 0; i < count; ++i) {
        parse_frame(texts[i], &frames[i], auto_trans, transparent, &width);
        if(frames[i].row_count > height) {
            height = frames[i].row_count;
        }
    }
    *max_width = width;
    *max_height = height;
    return frames;
}

static void apply_default_colors(SpriteFrame *frames, size_t frame_count, char default_color) {
    for(size_t i = 0; i < frame_count; ++i) {
        SpriteFrame *frame = &frames[i];
        for(int row = 0; row < frame->row_count; ++row) {
            FrameRow *r = &frame->rows[row];
            for(int col = 0; col < r->length; ++col) {
                r->colors[col] = default_color;
                r->attrs[col] = 0;
            }
        }
    }
}

static void apply_mask(SpriteFrame *frames, const char *mask_text, size_t frame_index) {
    if(!mask_text) { return; }
    const char *cursor = skip_leading_newline(mask_text);
    SpriteFrame *frame = &frames[frame_index];
    int row_index = 0;

    while(cursor && *cursor && row_index < frame->row_count) {
        const char *line_end = strchr(cursor, '\n');
        size_t len = line_end ? (size_t)(line_end - cursor) : strlen(cursor);

        FrameRow *row = &frame->rows[row_index];
        size_t limit = MIN(len, (size_t)row->length);
        for(size_t col = 0; col < limit; ++col) {
            char c = cursor[col];
            if(c == ' ' || c == '\0') { continue; }
            if(isalpha((unsigned char)c)) {
                if(isupper((unsigned char)c)) {
                    row->colors[col] = tolower((unsigned char)c);
                    row->attrs[col] = A_BOLD;
                } else {
                    row->colors[col] = c;
                    row->attrs[col] = 0;
                }
            }
        }

        if(!line_end) { break; }
        cursor = line_end + 1;
        row_index++;
    }
}

static void apply_color_masks(SpriteFrame *frames, size_t frame_count, const char *const *masks, size_t mask_count, char default_color) {
    apply_default_colors(frames, frame_count, default_color);
    if(!masks || mask_count == 0) { return; }
    for(size_t i = 0; i < frame_count; ++i) {
        const char *mask = masks[i < mask_count ? i : mask_count - 1];
        apply_mask(frames, mask, i);
    }
}

static char *generate_name(void) {
    static int counter = 0;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "entity_%d", counter++);
    return dup_string(buffer);
}

Entity *entity_create(const EntitySpec *spec) {
    if(!spec || !spec->shape_frames || spec->shape_frame_count == 0) {
        return NULL;
    }

    Entity *entity = calloc(1, sizeof(Entity));
    if(!entity) { return NULL; }

    entity->name = spec->name ? dup_string(spec->name) : generate_name();
    entity->type = spec->type ? dup_string(spec->type) : dup_string("entity");
    entity->transparent = spec->transparent ? spec->transparent : '?';
    entity->wrap = spec->wrap;
    entity->physical = spec->physical;
    entity->die_offscreen_flag = spec->die_offscreen;
    entity->die_frame_counter = spec->die_frame;
    entity->has_die_frame = spec->has_die_frame;
    entity->die_time_epoch = spec->die_time;
    entity->has_die_time = spec->has_die_time;
    entity->depth = spec->has_depth ? spec->depth : 1;

    int max_width = 0;
    int max_height = 0;
    entity->frames = build_frames(spec->shape_frames, spec->shape_frame_count, spec->auto_trans, entity->transparent, &max_width, &max_height);
    if(!entity->frames) {
        entity_destroy(entity);
        return NULL;
    }
    entity->frame_count = spec->shape_frame_count;
    entity->width = max_width;
    entity->height = max_height;

    char default_color = color_id_from_name(spec->default_color);
    entity->default_color = default_color;
    apply_color_masks(entity->frames, entity->frame_count, spec->color_frames, spec->color_frame_count, default_color);

    if(spec->has_position) {
        entity->x = spec->position[0];
        entity->y = spec->position[1];
        entity->z = spec->position[2];
    } else {
        entity->x = entity->y = entity->z = 0.0;
    }

    if(spec->has_callback_args) {
        memcpy(entity->callback_args, spec->callback_args, sizeof(entity->callback_args));
        entity->has_callback_args = true;
    } else {
        entity->callback_args[0] = entity->callback_args[1] = entity->callback_args[2] = entity->callback_args[3] = 0.0;
        entity->has_callback_args = false;
    }

    if(spec->callback) {
        entity->callback = spec->callback;
    } else if(entity->has_callback_args) {
        entity->callback = entity_move_default;
    } else {
        entity->callback = NULL;
    }

    entity->collision_handler = spec->collision_handler;
    entity->death_cb = spec->death_cb;

    entity->collisions = NULL;
    entity->collision_count = 0;
    entity->collision_capacity = 0;

    return entity;
}

void entity_destroy(Entity *entity) {
    if(!entity) { return; }
    free(entity->name);
    free(entity->type);
    free_frames(entity->frames, entity->frame_count);
    free(entity->collisions);
    free(entity);
}

const char *entity_name(const Entity *entity) {
    return entity ? entity->name : NULL;
}

const char *entity_type(const Entity *entity) {
    return entity ? entity->type : NULL;
}

int entity_width(const Entity *entity) {
    return entity ? entity->width : 0;
}

int entity_height(const Entity *entity) {
    return entity ? entity->height : 0;
}

int entity_depth(const Entity *entity) {
    return entity ? entity->depth : 0;
}

void entity_get_position(const Entity *entity, double *x, double *y, double *z) {
    if(!entity) { return; }
    if(x) { *x = entity->x; }
    if(y) { *y = entity->y; }
    if(z) { *z = entity->z; }
}

void entity_set_position(Entity *entity, double x, double y, double z) {
    if(!entity) { return; }
    entity->x = x;
    entity->y = y;
    entity->z = z;
}

double *entity_callback_args(Entity *entity) {
    return entity ? entity->callback_args : NULL;
}

void entity_set_callback_args(Entity *entity, const double args[4]) {
    if(!entity || !args) { return; }
    memcpy(entity->callback_args, args, sizeof(entity->callback_args));
    entity->has_callback_args = true;
}

void entity_move_default(Entity *entity, Animation *anim) {
    if(!entity) { return; }
    double new_x = entity->x + entity->callback_args[0];
    double new_y = entity->y + entity->callback_args[1];
    double new_z = entity->z + entity->callback_args[2];
    double frame_delta = entity->callback_args[3];

    if(entity->wrap && anim) {
        int width = animation_width(anim);
        int height = animation_height(anim);
        if(width > 0) {
            while(new_x >= width) { new_x -= width; }
            while(new_x < 0) { new_x += width; }
        }
        if(height > 0) {
            while(new_y >= height) { new_y -= height; }
            while(new_y < 0) { new_y += height; }
        }
    }

    entity->x = new_x;
    entity->y = new_y;
    entity->z = new_z;

    if(entity->frame_count > 0 && frame_delta != 0.0) {
        entity->frame_cursor += frame_delta;
        int total = (int)entity->frame_count;
        while(entity->frame_cursor >= total) { entity->frame_cursor -= total; }
        while(entity->frame_cursor < 0) { entity->frame_cursor += total; }
        entity->current_frame = (int)entity->frame_cursor;
    }
}

void entity_set_animation(Entity *entity, Animation *anim) {
    if(entity) {
        entity->animation = anim;
    }
}

Animation *entity_animation(const Entity *entity) {
    return entity ? entity->animation : NULL;
}

void entity_mark_for_removal(Entity *entity) {
    if(entity) {
        entity->marked_for_removal = true;
    }
}

bool entity_marked_for_removal(const Entity *entity) {
    return entity ? entity->marked_for_removal : false;
}

void entity_clear_removal_flag(Entity *entity) {
    if(entity) { entity->marked_for_removal = false; }
}

void entity_kill(Entity *entity) {
    if(!entity) { return; }
    if(entity->animation) {
        animation_delete_entity(entity->animation, entity);
    } else {
        entity_mark_for_removal(entity);
    }
}

size_t entity_collision_count(const Entity *entity) {
    return entity ? entity->collision_count : 0;
}

Entity **entity_collisions(Entity *entity) {
    return entity ? entity->collisions : NULL;
}

void entity_clear_collisions(Entity *entity) {
    if(entity) {
        entity->collision_count = 0;
    }
}

void entity_add_collision(Entity *entity, Entity *other) {
    if(!entity || !other) { return; }
    ensure_collision_capacity(entity, entity->collision_count + 1);
    if(entity->collision_capacity >= entity->collision_count + 1) {
        entity->collisions[entity->collision_count++] = other;
    }
}

void entity_set_current_frame(Entity *entity, int frame) {
    if(!entity || entity->frame_count == 0) { return; }
    if(frame < 0) { frame = 0; }
    if(frame >= (int)entity->frame_count) { frame = (int)entity->frame_count - 1; }
    entity->current_frame = frame;
    entity->frame_cursor = frame;
}

int entity_current_frame(const Entity *entity) {
    return entity ? entity->current_frame : 0;
}

void entity_set_wrap(Entity *entity, bool wrap) {
    if(entity) { entity->wrap = wrap; }
}

bool entity_wrap(const Entity *entity) {
    return entity ? entity->wrap : false;
}

void entity_set_physical(Entity *entity, bool physical) {
    if(entity) { entity->physical = physical; }
}

bool entity_is_physical(const Entity *entity) {
    return entity ? entity->physical : false;
}

bool entity_die_offscreen(const Entity *entity) {
    return entity ? entity->die_offscreen_flag : false;
}

void entity_set_die_offscreen(Entity *entity, bool value) {
    if(entity) { entity->die_offscreen_flag = value; }
}

int entity_die_frame(const Entity *entity) {
    if(!entity || !entity->has_die_frame) { return -1; }
    return entity->die_frame_counter;
}

void entity_set_die_frame(Entity *entity, int frames) {
    if(entity) {
        if(frames < 0) {
            entity->has_die_frame = false;
            entity->die_frame_counter = -1;
        } else {
            entity->die_frame_counter = frames;
            entity->has_die_frame = true;
        }
    }
}

void entity_tick_die_frame(Entity *entity) {
    if(entity && entity->has_die_frame && entity->die_frame_counter > 0) {
        entity->die_frame_counter--;
    }
}

bool entity_die_frame_expired(const Entity *entity) {
    return (entity && entity->has_die_frame && entity->die_frame_counter <= 0);
}

bool entity_die_frame_active(const Entity *entity) {
    return entity ? entity->has_die_frame : false;
}

bool entity_consume_die_frame(Entity *entity) {
    if(!entity || !entity->has_die_frame) { return false; }
    int remaining = entity->die_frame_counter;
    entity->die_frame_counter--;
    return remaining <= 0;
}

void entity_set_die_time(Entity *entity, double epoch_seconds) {
    if(entity) {
        entity->die_time_epoch = epoch_seconds;
        entity->has_die_time = true;
    }
}

bool entity_die_time_reached(const Entity *entity, double now) {
    return (entity && entity->has_die_time && now >= entity->die_time_epoch);
}

void entity_set_callback(Entity *entity, EntityCallback cb) {
    if(entity) { entity->callback = cb; }
}

EntityCallback entity_callback(const Entity *entity) {
    return entity ? entity->callback : NULL;
}

void entity_set_collision_handler(Entity *entity, EntityCollisionHandler handler) {
    if(entity) { entity->collision_handler = handler; }
}

EntityCollisionHandler entity_collision_handler(const Entity *entity) {
    return entity ? entity->collision_handler : NULL;
}

void entity_set_death_callback(Entity *entity, EntityDeathCallback cb) {
    if(entity) { entity->death_cb = cb; }
}

EntityDeathCallback entity_death_callback(const Entity *entity) {
    return entity ? entity->death_cb : NULL;
}

char entity_transparent(const Entity *entity) {
    return entity ? entity->transparent : ' ';
}

int entity_frame_row_count(const Entity *entity, int frame_index) {
    if(!entity || entity->frame_count == 0) { return 0; }
    int idx = frame_index;
    int total = (int)entity->frame_count;
    if(idx < 0) { idx = (idx % total + total) % total; }
    idx %= total;
    return entity->frames[idx].row_count;
}

bool entity_frame_row_view(const Entity *entity, int frame_index, int row_index, FrameRowView *view) {
    if(!entity || !view || entity->frame_count == 0) { return false; }
    int idx = frame_index;
    int total = (int)entity->frame_count;
    if(idx < 0) { idx = (idx % total + total) % total; }
    idx %= total;
    SpriteFrame *frame = &entity->frames[idx];
    if(row_index < 0 || row_index >= frame->row_count) { return false; }
    FrameRow *row = &frame->rows[row_index];
    view->length = row->length;
    view->glyphs = row->glyphs;
    view->colors = row->colors;
    view->attrs = row->attrs;
    return true;
}

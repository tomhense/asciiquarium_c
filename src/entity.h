#ifndef ENTITY_H
#define ENTITY_H

#include <stddef.h>
#include <stdbool.h>
#include <curses.h>

typedef struct Animation Animation;
typedef struct Entity Entity;

typedef void (*EntityCallback)(Entity *entity, Animation *anim);
typedef void (*EntityCollisionHandler)(Entity *entity, Animation *anim);
typedef void (*EntityDeathCallback)(Entity *entity, Animation *anim);

typedef struct {
    const char      *name;
    const char      *type;
    const char *const *shape_frames;
    size_t           shape_frame_count;
    const char *const *color_frames;
    size_t           color_frame_count;
    const char      *default_color;
    bool             auto_trans;
    char             transparent;
    double           position[3];
    bool             has_position;
    double           callback_args[4];
    bool             has_callback_args;
    EntityCallback   callback;
    EntityCollisionHandler collision_handler;
    EntityDeathCallback    death_cb;
    bool             wrap;
    bool             physical;
    bool             die_offscreen;
    int              die_frame;
    bool             has_die_frame;
    double           die_time;
    bool             has_die_time;
    int              depth;
    bool             has_depth;
} EntitySpec;

typedef struct {
    int length;
    const char *glyphs;
    const char *colors;
    const chtype *attrs;
} FrameRowView;

Entity *entity_create(const EntitySpec *spec);
void entity_destroy(Entity *entity);

const char *entity_name(const Entity *entity);
const char *entity_type(const Entity *entity);
int entity_width(const Entity *entity);
int entity_height(const Entity *entity);
int entity_depth(const Entity *entity);
void entity_get_position(const Entity *entity, double *x, double *y, double *z);
void entity_set_position(Entity *entity, double x, double y, double z);

double *entity_callback_args(Entity *entity);
void entity_set_callback_args(Entity *entity, const double args[4]);

void entity_move_default(Entity *entity, Animation *anim);
void entity_set_animation(Entity *entity, Animation *anim);
Animation *entity_animation(const Entity *entity);

void entity_mark_for_removal(Entity *entity);
bool entity_marked_for_removal(const Entity *entity);
void entity_clear_removal_flag(Entity *entity);
void entity_kill(Entity *entity);

size_t entity_collision_count(const Entity *entity);
Entity **entity_collisions(Entity *entity);
void entity_clear_collisions(Entity *entity);
void entity_add_collision(Entity *entity, Entity *other);

void entity_set_current_frame(Entity *entity, int frame);
int entity_current_frame(const Entity *entity);

void entity_set_wrap(Entity *entity, bool wrap);
bool entity_wrap(const Entity *entity);

void entity_set_physical(Entity *entity, bool physical);
bool entity_is_physical(const Entity *entity);

bool entity_die_offscreen(const Entity *entity);
void entity_set_die_offscreen(Entity *entity, bool value);
int entity_die_frame(const Entity *entity);
void entity_set_die_frame(Entity *entity, int frames);
void entity_tick_die_frame(Entity *entity);
bool entity_die_frame_expired(const Entity *entity);
bool entity_die_frame_active(const Entity *entity);
bool entity_consume_die_frame(Entity *entity);
void entity_set_die_time(Entity *entity, double epoch_seconds);
bool entity_die_time_reached(const Entity *entity, double now);

void entity_set_callback(Entity *entity, EntityCallback cb);
EntityCallback entity_callback(const Entity *entity);
void entity_set_collision_handler(Entity *entity, EntityCollisionHandler handler);
EntityCollisionHandler entity_collision_handler(const Entity *entity);
void entity_set_death_callback(Entity *entity, EntityDeathCallback cb);
EntityDeathCallback entity_death_callback(const Entity *entity);

char entity_transparent(const Entity *entity);

int entity_frame_row_count(const Entity *entity, int frame_index);
bool entity_frame_row_view(const Entity *entity, int frame_index, int row_index, FrameRowView *view);

#endif // ENTITY_H

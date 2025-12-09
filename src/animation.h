#ifndef ANIMATION_H
#define ANIMATION_H

#include <stdbool.h>
#include <stddef.h>
#include <curses.h>

#include "entity.h"

typedef struct Animation Animation;

typedef struct {
    Entity **items;
    size_t count;
} EntityArray;

Animation *animation_create(void);
void animation_destroy(Animation *anim);

void animation_enable_color(Animation *anim, bool enable);
bool animation_color_enabled(const Animation *anim);

int animation_width(const Animation *anim);
int animation_height(const Animation *anim);
void animation_update_term_size(Animation *anim);

void animation_add_entity(Animation *anim, Entity *entity);
void animation_delete_entity(Animation *anim, Entity *entity);
void animation_remove_all(Animation *anim);

EntityArray animation_get_entities_of_type(Animation *anim, const char *type);
void animation_free_entity_array(EntityArray *arr);

void animation_redraw_screen(Animation *anim);
void animation_animate(Animation *anim);

void animation_request_exit(Animation *anim);
bool animation_should_exit(const Animation *anim);

#endif // ANIMATION_H

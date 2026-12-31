/*-*****************************************************************************

MMBasic for Linux (MMB4L)

sprite.c

Copyright 2021-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
   be displayed on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham, Peter Mather and Thomas Hugo Williams.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

#include <assert.h>

#include "bitset.h"
#include "error.h"
#include "interrupt.h"
#include "memory.h"
#include "sprite.h"
#include "utility.h"

MmSurfaceId sprite_last_collision = SPRITE_NO_COLLISION;
MmGraphicsColour sprite_transparent_colour = RGB_BLACK;
Stack sprite_z_stack;
SpriteStatic sprite_statics[SPRITE_MAX_STATIC + 1];
MmSurfaceId sprite_static_hit_id = -1;
int sprite_static_hit_object = -1;

static int sprite_static_top = 0;  // No object above this one is active.
static bool sprite_initialised = false;
static bool sprite_all_hidden = false;
static MmSurfaceId sprite_scene_met[GRAPHICS_MAX_ID + 1];  // SPRITE(C, 0, n), see sprite_like_version_8()
static uint32_t sprite_scene_count = 0;

/**
 * On the PicoMite and the CMM2 layer 0 is always under the others, and a collision is reported when it
 * begins and not again while it lasts. MMB4L's own device reports those there are.
 */
static inline bool sprite_like_version_8() {
    return mmb_features.graphics_type != kGraphicsTypeMmb4l;
}

MmResult sprite_init() {
    if (sprite_initialised) return kOk;
    ON_FAILURE_RETURN(stack_init(&sprite_z_stack, MmSurfaceId, GRAPHICS_MAX_SURFACES, NULL));
    sprite_all_hidden = false;
    sprite_initialised = true;
    sprite_last_collision = SPRITE_NO_COLLISION;
    return kOk;
}

MmResult sprite_term() {
    if (!sprite_initialised) return kOk;
    ON_FAILURE_RETURN(stack_term(&sprite_z_stack));
    sprite_initialised = false;
    return kOk;
}

void sprite_static_clear() {
    memset(sprite_statics, 0, sizeof(sprite_statics));
    sprite_static_top = 0;
    sprite_static_hit_id = -1;
    sprite_static_hit_object = -1;
}

void sprite_static_set(int number, const SpriteStatic *object) {
    sprite_statics[number] = *object;
    if (number > sprite_static_top) sprite_static_top = number;
    while (sprite_static_top > 0 && !sprite_statics[sprite_static_top].active) sprite_static_top--;
}

static inline MmSurface *sprite_first_active() {
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type == kGraphicsSprite) return &graphics_surfaces[id];
    }
    return NULL;
}

static inline MmSurface *sprite_next_active(MmSurface *sprite) {
    for (MmSurfaceId id = sprite->id + 1; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type == kGraphicsSprite) return &graphics_surfaces[id];
    }
    return NULL;
}

MmResult sprite_count(size_t *total) {
    *total = sprite_initialised ? stack_size(&sprite_z_stack) : 0;  // no graphics yet, so no stack
    return kOk;
}

MmResult sprite_count_on_layer(unsigned layer, size_t *total) {
    *total = 0;
    if (!sprite_initialised) return kOk;
    const MmSurfaceId *base = (MmSurfaceId *) sprite_z_stack.storage;
    const MmSurfaceId *top = (MmSurfaceId *) sprite_z_stack.top;
    for (const MmSurfaceId *pid = top - 1; pid >= base; --pid) {
        MmSurface *s = &graphics_surfaces[*pid];
        if (s->type == kGraphicsSprite && s->layer == layer) (*total)++;
    }
    return kOk;
}

MmResult sprite_destroy(MmSurface *sprite) {
    return graphics_surface_destroy(sprite);
}

void sprite_forget_collisions() {
    sprite_scene_count = 0;
}

MmResult sprite_destroy_all() {
    MmResult result = kOk;
    // Hidden ones have nothing to restore; on version 8's devices the pictures stay on the screen.
    if (sprite_all_hidden || sprite_like_version_8()) {
        while (stack_size(&sprite_z_stack) > 0) {
            MmSurfaceId id = -1;
            ON_FAILURE_RETURN(stack_pop(&sprite_z_stack, &id));
            // One closed while hidden is still on the stack, and its id may be another surface's by now.
            if (graphics_surfaces[id].type == kGraphicsSprite) graphics_surfaces[id].type = kGraphicsInactiveSprite;
        }
    }
    sprite_all_hidden = false;
    sprite_forget_collisions();
    for (MmSurfaceId id = 0; SUCCEEDED(result) && id <= GRAPHICS_MAX_ID; ++id) {
        MmSurface *sprite = &graphics_surfaces[id];
        switch (sprite->type) {
            case kGraphicsSprite:
            case kGraphicsInactiveSprite:
                result = sprite_destroy(sprite);
                break;
            default:
                // Do nothing.
                break;
        }
    }
    return result;
}

/**
 * Renders a sprite.
 *
 * @param  sprite  The sprite to render.
 * @param  dst     The surface to render the sprite to.
 */
static inline MmResult sprite_render(MmSurface *sprite, MmSurface *dst) {
    assert(sprite);
    assert(sprite->type == kGraphicsSprite || sprite->type == kGraphicsInactiveSprite);
    assert(dst);
    assert(dst->type != kGraphicsNone);
    return graphics_blit(0, 0, sprite->x, sprite->y, sprite->width, sprite->height, sprite, dst,
                         sprite->blit_flags, sprite_transparent_colour);
}

/**
 * Renders a sprite background.
 *
 * @param  sprite  The sprite whose background to render.
 * @param  dst     The surface to render the sprite to.
 */
static inline MmResult sprite_render_background(MmSurface *sprite, MmSurface *dst) {
    assert(sprite);
    assert(sprite->type == kGraphicsSprite || sprite->type == kGraphicsInactiveSprite);
    assert(dst);
    assert(dst->type != kGraphicsNone);
    MmSurface background =
        { .type = kGraphicsBuffer, .width = sprite->width, .height = sprite->height,
          .pixels = sprite->background };
    return graphics_blit(0, 0, sprite->x, sprite->y, sprite->width, sprite->height, &background,
                         dst, 0x0, -1);
}

/**
 * Updates a sprites 'background' property.
 *
 * @param  sprite  The sprite to update.
 * @param  src     The surface to copy the background from.
 */
static inline MmResult sprite_update_background(MmSurface *sprite, MmSurface *src) {
    assert(sprite);
    assert(sprite->type == kGraphicsSprite || sprite->type == kGraphicsInactiveSprite);
    assert(src);
    assert(src->type != kGraphicsNone);
    MmSurface background =
        { .type = kGraphicsBuffer, .width = sprite->width, .height = sprite->height,
          .pixels = sprite->background };
    return graphics_blit(sprite->x, sprite->y, 0, 0, sprite->width, sprite->height, src,
                         &background, 0x0, -1);
}

MmResult sprite_get_num_collisions(MmSurface *sprite, uint32_t *count) {
    if (sprite_like_version_8()) {
        *count = sprite->met_count;
        return kOk;
    }
    *count = 0;
    for (MmSurface *other = sprite_first_active(); other; other = sprite_next_active(other)) {
        *count += bitset_get(sprite->sprite_collisions, other->id) ? 1 : 0;
    }
    if (sprite->edge_collisions) (*count)++;
    for (uint64_t bits = sprite->static_collisions; bits; bits &= bits - 1) (*count)++;
    return kOk;
}

MmResult sprite_get_collision(MmSurface *sprite, uint32_t n, MmSurfaceId *id) {
    assert(n != 0);
    *id = -1;
    if (sprite_like_version_8()) {
        if (n <= sprite->met_count) *id = sprite->met[n - 1];
        return kOk;
    }
    uint32_t count = 0;
    for (MmSurface *other = sprite_first_active(); other; other = sprite_next_active(other)) {
        if (bitset_get(sprite->sprite_collisions, other->id)) {
            count++;
            if (count == n) {
                *id = other->id;
                break;
            }
        }
    }
    if (*id == -1 && sprite->edge_collisions) {
        count++;
        if (count == n) {
            *id = 0xFFF0 | sprite->edge_collisions;
        }
    }
    for (int i = 1; *id == -1 && i <= SPRITE_MAX_STATIC; ++i) {
        if ((sprite->static_collisions >> (i - 1)) & 1) {
            count++;
            if (count == n) *id = 0xFF80 | i;
        }
    }
    return kOk;
}

static inline bool sprite_has_collided(MmSurface *sprite) {
    if (sprite->edge_collisions || sprite->static_collisions) return true;
    const size_t limit = 32 / sizeof(int);
    for (size_t i = 0; i < limit; ++i) {
        if (sprite->sprite_collisions[i]) return true;
    }
    return false;
}

MmResult sprite_get_num_collided_sprites(uint32_t *count) {
    if (sprite_like_version_8()) {
        *count = sprite_scene_count;
        return kOk;
    }
    *count = 0;
    for (MmSurface *sprite = sprite_first_active(); sprite; sprite = sprite_next_active(sprite)) {
        *count += sprite_has_collided(sprite) ? 1 : 0;
    }
    return kOk;
}

MmResult sprite_get_collided_sprite(uint32_t n, MmSurfaceId *id) {
    assert(n != 0);
    if (sprite_like_version_8()) {
        *id = n <= sprite_scene_count ? sprite_scene_met[n - 1] : -1;
        return kOk;
    }
    uint32_t count = 0;
    for (MmSurface *sprite = sprite_first_active(); sprite; sprite = sprite_next_active(sprite)) {
        if (sprite_has_collided(sprite)) {
            count++;
            if (count == n) {
                *id = sprite->id;
                return kOk;
            }
        }
    }
    *id = -1;
    return kOk;
}

static inline MmResult sprite_hide_internal(MmSurface *sprite, MmSurface *dst_surface) {
    assert(sprite->type == kGraphicsSprite);

    ON_FAILURE_RETURN(sprite_render_background(sprite, dst_surface));
    ON_FAILURE_RETURN(stack_remove(&sprite_z_stack, sprite->id));
    sprite->x = GRAPHICS_OFF_SCREEN;
    sprite->y = GRAPHICS_OFF_SCREEN;
    sprite->layer = 0xFF;
    sprite->next_x = GRAPHICS_OFF_SCREEN;
    sprite->next_y = GRAPHICS_OFF_SCREEN;
    sprite->type = kGraphicsInactiveSprite;

    return kOk;
}

MmResult sprite_hide(MmSurface *sprite) {
    if (sprite_all_hidden) return kSpritesAreHidden;
    switch (sprite->type) {
        case kGraphicsSprite: break;
        case kGraphicsInactiveSprite: return kSpriteInactive;
        default: return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    ON_FAILURE_RETURN(sprite_hide_internal(sprite, graphics_current));
    return sprite_update_collisions(sprite);
}

/**
 * Temporarily hides sprites.
 *
 * Specifically restores their background and changes them to type == kGraphicsInactiveSprite.
 *
 * @param  sprite  If not NULL then stop hiding sprites when we reach this sprite.
 *                 WITHOUT hiding this sprite.
 */
static MmResult sprite_tmp_hide(MmSurface *sprite) {
    const Stack *stack = &sprite_z_stack;
    const MmSurfaceId *base = (MmSurfaceId *) stack->storage;
    const MmSurfaceId *top = (MmSurfaceId *) stack->top;
    MmResult result = kOk;
    for (const MmSurfaceId *pid = top - 1; SUCCEEDED(result) && pid >= base; --pid) {
        MmSurface *s = &graphics_surfaces[*pid];
        if (s == sprite) break;
        result = sprite_render_background(s, graphics_current);
        s->type = kGraphicsInactiveSprite;
    }
    return result;
}

/**
 * Restores sprites temporarily hidden by calling sprite_tmp_hide().
 *
 * Specifically re-blits them and changes them to type == kGraphicsSprite.
 */
static MmResult sprite_tmp_restore() {
    const Stack *stack = &sprite_z_stack;
    const MmSurfaceId *base = (MmSurfaceId *) stack->storage;
    const MmSurfaceId *top = (MmSurfaceId *) stack->top;
    MmResult result = kOk;
    for (const MmSurfaceId *pid = base; SUCCEEDED(result) && pid < top; ++pid) {
        MmSurface *s = &graphics_surfaces[*pid];
        if (s->type == kGraphicsInactiveSprite) {
            s->type = kGraphicsSprite;
            result = sprite_update_background(s, graphics_current);
            if (SUCCEEDED(result)) result = sprite_render(s, graphics_current);
        }
    }
    return result;
}

MmResult sprite_hide_safe(MmSurface *sprite) {
    if (sprite_all_hidden) return kSpritesAreHidden;
    switch (sprite->type) {
        case kGraphicsSprite: break;
        case kGraphicsInactiveSprite: return kSpriteInactive;
        default: return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }

    // 1) Temporarily hide all sprites shown after this sprite.
    ON_FAILURE_RETURN(sprite_tmp_hide(sprite));

    // 2) Properly hide this sprite.
    ON_FAILURE_RETURN(sprite_hide(sprite));

    // 3) Restore sprites from step (1).
    ON_FAILURE_RETURN(sprite_tmp_restore());

    // 4) Update collisions for this sprite.
    return sprite_update_collisions(sprite);
}

MmResult sprite_hide_all() {
    if (sprite_all_hidden) return kSpritesAreHidden;
    ON_FAILURE_RETURN(sprite_tmp_hide(NULL));
    sprite_all_hidden = true;
    return kOk;
}

static inline void sprite_update_position(MmSurface *sprite) {
    if (sprite->next_x != GRAPHICS_OFF_SCREEN) {
        sprite->x = sprite->next_x;
        sprite->next_x = GRAPHICS_OFF_SCREEN;
    }
    if (sprite->next_y != GRAPHICS_OFF_SCREEN) {
        sprite->y = sprite->next_y;
        sprite->next_y = GRAPHICS_OFF_SCREEN;
    }
}

static inline MmResult sprite_update_all_positions() {
    const Stack *stack = &sprite_z_stack;
    const MmSurfaceId *base = (MmSurfaceId *) stack->storage;
    const MmSurfaceId *top = (MmSurfaceId *) stack->top;
    for (const MmSurfaceId *pid = base; pid < top; ++pid) {
        sprite_update_position(&graphics_surfaces[*pid]);
    }
    return kOk;
}

MmResult sprite_move() {
    ON_FAILURE_RETURN(sprite_hide_all());
    ON_FAILURE_RETURN(sprite_update_all_positions());
    return sprite_restore_all();
}

static inline bool sprite_check_for_edge_collision(MmSurface *sprite, MmSurface *surface) {
    assert(sprite);
    assert(surface);

    sprite->edge_collisions = 0x0;
    if (sprite->type != kGraphicsSprite) return false;
    if (sprite->x < 0) sprite->edge_collisions |= kSpriteEdgeLeft;
    if (sprite->y < 0) sprite->edge_collisions |= kSpriteEdgeTop;
    if (sprite->x + sprite->width > surface->width) sprite->edge_collisions |= kSpriteEdgeRight;
    if (sprite->y + sprite->height > surface->height) sprite->edge_collisions |= kSpriteEdgeBottom;

    // if (sprite->edge_collisions) {
    //     printf("Sprite %d has edge collision\n", sprite->id);
    //     printf("  0: 0b%010b\n", sprite->sprite_collisions[0]);
    //     printf("  1: 0b%010b\n", sprite->sprite_collisions[1]);
    //     printf("  2: 0b%010b\n", sprite->sprite_collisions[2]);
    //     printf("  3: 0b%010b\n", sprite->sprite_collisions[3]);
    //     printf("  4: 0b%010b\n", sprite->sprite_collisions[4]);
    //     printf("  5: 0b%010b\n", sprite->sprite_collisions[5]);
    //     printf("  6: 0b%010b\n", sprite->sprite_collisions[6]);
    //     printf("  7: 0b%010b\n", sprite->sprite_collisions[7]);
    //     printf("  *: 0b%010b\n", sprite->edge_collisions);
    // }

    return sprite->edge_collisions > 0;
}

/** Can two sprites meet, and do their rectangles overlap or touch ? */
static inline bool sprite_is_at(const MmSurface *sprite, const MmSurface *other) {
    if (sprite == other
            || (sprite->layer != other->layer && sprite->layer != 0 && other->layer != 0)) return false;
    return !(other->x + other->width < sprite->x || other->x > sprite->x + sprite->width
            || other->y + other->height < sprite->y || other->y > sprite->y + sprite->height);
}

static bool sprite_check_for_static_collision(MmSurface *sprite);

/**
 * Version 8's check of a sprite: fills met[].
 *
 * @param  alone  Only this one has moved: that it is met is no news to the other either.
 * @return        Has it met anything ?
 */
static bool sprite_find_met(MmSurface *sprite, bool alone) {
    int n = 0;
    for (MmSurface *other = sprite_first_active(); other; other = sprite_next_active(other)) {
        if (sprite_is_at(sprite, other)) {
            if (!bitset_get(sprite->sprite_collisions, other->id)) sprite->met[n++] = other->id;
            bitset_set(sprite->sprite_collisions, other->id);
            if (alone) bitset_set(other->sprite_collisions, sprite->id);
        } else {
            bitset_clear(sprite->sprite_collisions, other->id);
            if (alone) bitset_clear(other->sprite_collisions, sprite->id);
        }
    }
    const uint8_t before = sprite->edge_collisions;
    (void) sprite_check_for_edge_collision(sprite, graphics_current);
    for (int edge = kSpriteEdgeLeft; edge <= kSpriteEdgeBottom; edge <<= 1) {
        if (sprite->edge_collisions & ~before & edge) sprite->met[n++] = 0xFFF0 | edge;
    }
    (void) sprite_check_for_static_collision(sprite);
    for (int i = 1; i <= SPRITE_MAX_STATIC; ++i) {
        if ((sprite->static_collisions >> (i - 1)) & 1) sprite->met[n++] = 0xFF80 | i;
    }
    sprite->met_count = (uint8_t) n;
    return n > 0;
}

static inline bool sprite_check_for_sprite_collision(MmSurface *sprite, MmSurface *other) {
    assert(sprite->type == kGraphicsSprite);
    assert(other->type == kGraphicsSprite);

//    printf("Check for collision %d with %d\n", sprite->id, other->id);

    // 1. A sprite cannot collide with itself.
    // 2. Only active sprites can collide.
    // 3. Collisions can only occur between sprites on the same layer, or on layer zero.
    if ((sprite == other) ||
        (sprite->layer != other->layer && sprite->layer != 0 && other->layer != 0)) {
        bitset_clear(sprite->sprite_collisions, other->id);
        bitset_clear(other->sprite_collisions, sprite->id);
        return false;
    }

    // It is sufficient for the sprites (bounding boxes) to touch
    // for a collision to be registered, they do not have to overlap.
    bool collision = !(other->x + other->width < sprite->x ||
        other->x > sprite->x + sprite->width ||
        other->y + other->height < sprite->y ||
        other->y > sprite->y + sprite->height);

    if (collision) {
        bitset_set(sprite->sprite_collisions, other->id);
        bitset_set(other->sprite_collisions, sprite->id);
    } else {
        bitset_clear(sprite->sprite_collisions, other->id);
        bitset_clear(other->sprite_collisions, sprite->id);
    }

    return collision;
}

/** Checks a shown sprite against the static objects; they have to overlap, not only to touch. */
static bool sprite_check_for_static_collision(MmSurface *sprite) {
    sprite->static_collisions = 0;
    for (int i = 1; i <= sprite_static_top; ++i) {
        const SpriteStatic *object = &sprite_statics[i];
        if (!object->active
                || sprite->x + sprite->width <= object->x || sprite->x >= object->x + object->width
                || sprite->y + sprite->height <= object->y
                || sprite->y >= object->y + object->height) continue;
        sprite->static_collisions |= (uint64_t) 1 << (i - 1);
        sprite_static_hit_id = sprite->id;
        sprite_static_hit_object = i;
    }
    if (sprite->static_collisions) interrupt_fire(kInterruptSpriteStatic);
    return sprite->static_collisions != 0;
}

static inline void sprite_clear_collisions(MmSurface *sprite) {
    // Clear this sprites collisions with other sprites.
    bitset_reset(sprite->sprite_collisions, 256);

    // Clear other sprite's collisions with this sprite.
    // There may be more 'elegant' ways to do this, but I suspect just clearing the appropriate bit
    // for all surfaces without any checking logic may be fastest.
    for (MmSurfaceId id = 0; id < GRAPHICS_MAX_ID; ++id) {
        bitset_clear(graphics_surfaces[id].sprite_collisions, sprite->id);
    }

    // Clear this sprites collisions with edges and static objects.
    sprite->edge_collisions = 0x0;
    sprite->static_collisions = 0;
    sprite->met_count = 0;
}

MmResult sprite_update_collisions(MmSurface *sprite) {
    assert(sprite);

    if (!sprite_like_version_8() || sprite->type != kGraphicsSprite) sprite_clear_collisions(sprite);

    switch (sprite->type) {
        case kGraphicsSprite: break;
        case kGraphicsInactiveSprite: return kOk;
        default: return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    assert(sprite->type == kGraphicsSprite);

    //printf("Update collisions for %d\n", sprite->id - 128);

    bool has_collision = false;
    if (sprite_like_version_8()) {
        sprite_scene_count = 0;
        has_collision = sprite_find_met(sprite, true);
    }

    // Check for collisions with other sprites.
    for (MmSurface *other = sprite_like_version_8() ? NULL : sprite_first_active(); other;
         other = sprite_next_active(other)) {
        //printf("  %d\n", other->id - 128);
        has_collision |= sprite_check_for_sprite_collision(sprite, other);
    }

    //if (has_collision) printf("Sprite %d has collision\n", sprite->id - 128);

    // Check for collisions with surface edge.
    if (!sprite_like_version_8()) {
        has_collision |= sprite_check_for_edge_collision(sprite, graphics_current);
        has_collision |= sprite_check_for_static_collision(sprite);
    }

    // if (has_collision) {
    //     printf("Sprite %d has collision\n", sprite->id);
    //     printf("  0: 0b%010b\n", sprite->sprite_collisions[0]);
    //     printf("  1: 0b%010b\n", sprite->sprite_collisions[1]);
    //     printf("  2: 0b%010b\n", sprite->sprite_collisions[2]);
    //     printf("  3: 0b%010b\n", sprite->sprite_collisions[3]);
    //     printf("  4: 0b%010b\n", sprite->sprite_collisions[4]);
    //     printf("  5: 0b%010b\n", sprite->sprite_collisions[5]);
    //     printf("  6: 0b%010b\n", sprite->sprite_collisions[6]);
    //     printf("  7: 0b%010b\n", sprite->sprite_collisions[7]);
    //     printf("  *: 0b%010b\n", sprite->edge_collisions);
    // }

    if (has_collision) {
        sprite_last_collision = sprite->id;
        interrupt_fire(kInterruptSpriteCollision);
    } else {
        sprite_last_collision = SPRITE_NO_COLLISION;
    }

    return kOk;
}

/** Clears all collisions for active sprites. */
static inline void sprite_clear_all_collisions() {
    for (MmSurface *sprite = sprite_first_active(); sprite; sprite = sprite_next_active(sprite)) {
        bitset_reset(sprite->sprite_collisions, 256);
        sprite->edge_collisions = 0x0;        sprite->static_collisions = 0;
    }
}

MmResult sprite_update_all_collisions() {
    if (!sprite_like_version_8()) sprite_clear_all_collisions();

    bool has_collision = false;
    sprite_scene_count = 0;

    for (MmSurface *sprite = sprite_first_active(); sprite; sprite = sprite_next_active(sprite)) {
        if (sprite_like_version_8()) {
            if (sprite_find_met(sprite, false)) sprite_scene_met[sprite_scene_count++] = sprite->id;
            has_collision = sprite_scene_count > 0;
            continue;
        }

        // Check for collisions with other sprites.
        for (MmSurface *other = sprite_next_active(sprite); other; other = sprite_next_active(other)) {
            has_collision |= sprite_check_for_sprite_collision(sprite, other);
        }

        // Check for collisions with surface edge.
        has_collision |= sprite_check_for_edge_collision(sprite, graphics_current);
        has_collision |= sprite_check_for_static_collision(sprite);
    }

    if (has_collision) {
        sprite_last_collision = SPRITE_SCROLL_COLLISION;
        interrupt_fire(kInterruptSpriteCollision);
    } else {
        sprite_last_collision = SPRITE_NO_COLLISION;
    }

    return kOk;
}

MmResult sprite_get_collision_bitset(MmSurface *sprite, uint8_t start, uint64_t *bitset) {
    if (sprite->type != kGraphicsSprite && sprite->type != kGraphicsInactiveSprite) {
        return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    CHECK_PARAM(start % 64 == 0);
    *bitset = ((uint64_t *) sprite->sprite_collisions)[start / 64];
    return kOk;
}

MmResult sprite_restore_all() {
    if (!sprite_all_hidden) return kSpritesNotHidden;
    if (sprite_like_version_8()) {  // SPRITE NEXT's places, but for layer 0
        const MmSurfaceId *top = (MmSurfaceId *) sprite_z_stack.top;
        for (const MmSurfaceId *pid = (MmSurfaceId *) sprite_z_stack.storage; pid < top; ++pid) {
            if (graphics_surfaces[*pid].layer != 0) sprite_update_position(&graphics_surfaces[*pid]);
        }
    }
    ON_FAILURE_RETURN(sprite_tmp_restore());
    sprite_all_hidden = false;
    return sprite_update_all_collisions();
}

/** The part of the current surface that is scrolled. */
typedef struct {
    int x;
    int y;
    int width;
    int height;
} ScrollArea;

/** Moves a rectangle right and up, as the background; its centre wraps round in the area. */
static void sprite_translate(int *x, int *y, int width, int height, int dx, int dy,
                             const ScrollArea *area) {
    int xs = *x + (width >> 1) - area->x + dx;
    if (xs >= area->width) {
        xs -= area->width;
    } else if (xs < 0) {
        xs += area->width;
    }
    *x = xs + area->x - (width >> 1);

    int ys = *y + (height >> 1) - area->y - dy;
    if (ys >= area->height) {
        ys -= area->height;
    } else if (ys < 0) {
        ys += area->height;
    }
    *y = ys + area->y - (height >> 1);
}

static bool sprite_is_centre_in(int x, int y, int width, int height, const ScrollArea *area) {
    const int xs = x + (width >> 1) - area->x;
    const int ys = y + (height >> 1) - area->y;
    return xs >= 0 && xs < area->width && ys >= 0 && ys < area->height;
}

/** Scrolls a part of a surface; the colours are those of graphics_scroll(). */
static MmResult sprite_scroll_pixels(MmSurface *surface, const ScrollArea *area, int dx, int dy,
                                     MmGraphicsColour colour) {
    const int w = area->width, h = area->height;
    uint32_t *copy = malloc((size_t) w * h * sizeof(uint32_t));
    if (!copy) return kOutOfMemory;
    uint32_t *pixels = surface->pixels
            + (size_t) graphics_top_row(surface, area->y, area->height) * surface->width + area->x;
    for (int y = 0; y < h; ++y) {
        memcpy(copy + (size_t) y * w, pixels + (size_t) y * surface->width, w * sizeof(uint32_t));
    }
    // In each row what stays in the area, and the gap it leaves on one side.
    const int gap = abs(dx);
    const int kept_to = max(dx, 0), kept_from = max(-dx, 0);
    const int gap_to = dx > 0 ? 0 : w - gap, gap_from = dx > 0 ? w - gap : 0;
    for (int y = 0; y < h; ++y) {
        uint32_t *dst = pixels + (size_t) y * surface->width;
        const uint32_t *src = copy + (size_t) ((y + dy + h) % h) * w;
        const bool wrap = colour == -2, inside = y + dy >= 0 && y + dy < h;
        if (inside || wrap) {
            memcpy(dst + kept_to, src + kept_from, (w - gap) * sizeof(uint32_t));
        } else if (colour != -1) {
            for (int x = 0; x < w; ++x) dst[x] = colour;
        }
        if (wrap) {
            memcpy(dst + gap_to, src + gap_from, gap * sizeof(uint32_t));
        } else if (colour != -1) {
            for (int x = 0; x < gap; ++x) dst[gap_to + x] = colour;
        }
    }
    free(copy);
    surface->dirty = true;
    return kOk;
}

/** @param  whole  The area is the whole surface, and what is off it moves too. */
static MmResult sprite_scroll_internal(const ScrollArea *area, bool whole, int dx, int dy,
                                       MmGraphicsColour colour) {
    if (dx == 0 && dy == 0) return kOk;

    // Temporarily hide all sprites.
    ON_FAILURE_RETURN(sprite_tmp_hide(NULL));

    const int up = graphics_y_up ? -dy : dy;  // What is drawn moves up the screen by dy.
    const MmSurfaceId *base = (MmSurfaceId *) sprite_z_stack.storage;
    const MmSurfaceId *top = (MmSurfaceId *) sprite_z_stack.top;
    for (const MmSurfaceId *pid = top - 1; pid >= base; --pid) {
        MmSurface *s = &graphics_surfaces[*pid];
        if (s->layer != 0) {
            // Update position of other sprites.
            sprite_update_position(s);
        } else if (whole || sprite_is_centre_in(s->x, s->y, s->width, s->height, area)) {
            // Translate the layer 0 sprites.
            sprite_translate(&s->x, &s->y, s->width, s->height, dx, up, area);
        }
    }

    // The static objects belong to the background.
    for (int i = 1; i <= sprite_static_top; ++i) {
        SpriteStatic *s = &sprite_statics[i];
        if (s->active && (whole || sprite_is_centre_in(s->x, s->y, s->width, s->height, area))) {
            sprite_translate(&s->x, &s->y, s->width, s->height, dx, up, area);
        }
    }

    // Scroll the background.
    if (colour < -2) colour = RGB_WHITE;
    ON_FAILURE_RETURN(whole ? graphics_scroll(graphics_current, dx, dy, colour)
                            : sprite_scroll_pixels(graphics_current, area, dx, dy, colour));

    // Restore temporarily hidden sprites.
    ON_FAILURE_RETURN(sprite_tmp_restore());

    // Update collision state.
    return sprite_update_all_collisions();
}

MmResult sprite_scroll(int dx, int dy, MmGraphicsColour colour) {
    const ScrollArea area = { 0, 0, graphics_current->width, graphics_current->height };
    return sprite_scroll_internal(&area, true, dx, dy, colour);
}

MmResult sprite_scroll_area(int x, int y, int width, int height, int dx, int dy,
                            MmGraphicsColour colour) {
    if (sprite_all_hidden) return kSpritesAreHidden;
    const ScrollArea area = { x, y, width, height };
    return sprite_scroll_internal(&area, false, dx, dy, colour);
}

static inline bool sprite_is_empty_pixel(uint32_t pixel) {
    if (pixel == (uint32_t) sprite_transparent_colour || pixel >> 24 == 0) return true;
    // As graphics_blit() knows it where there is no transparency of its own.
    return graphics_colour_depth != 12 && mmb_features.graphics_type != kGraphicsTypeMmb4l
            && (pixel & 0xFFFFFF) == ((uint32_t) sprite_transparent_colour & 0xFFFFFF);
}

/** Of two depths from opposite sides the smaller one counts, and neither if they are equal. */
static inline void sprite_keep_nearer(int *a, int *b) {
    if (*a == 0 || *b == 0) return;
    const int depth_a = *a, depth_b = *b;
    if (depth_a >= depth_b) *a = 0;
    if (depth_b >= depth_a) *b = 0;
}

int sprite_background_hits(MmSurface *sprite) {
    int *hits = sprite->background_hits;
    memset(hits, 0, sizeof(sprite->background_hits));
    if (sprite->type != kGraphicsSprite) return 0;

    // The first and last pixel of the image in each row and column.
    const int w = sprite->width, h = sprite->height;
    int *left = GetTempMemory(2 * (size_t) (w + h) * sizeof(int));
    int *right = left + h, *top = right + h, *bottom = top + w;
    for (int y = 0; y < h; ++y) { left[y] = w; right[y] = -1; }
    for (int x = 0; x < w; ++x) { top[x] = h; bottom[x] = -1; }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (sprite_is_empty_pixel(sprite->pixels[(size_t) y * w + x])) continue;
            left[y] = min(left[y], x);
            right[y] = x;
            top[x] = min(top[x], y);
            bottom[x] = y;
        }
    }

    int result = 0;
    const int first_row = graphics_top_row(graphics_current, sprite->y, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // What is off the surface was not saved.
            if (sprite->x + x < 0 || sprite->x + x >= graphics_current->width
                    || first_row + y < 0 || first_row + y >= graphics_current->height
                    || sprite_is_empty_pixel(sprite->background[(size_t) y * w + x])) continue;
            result = max(result, 1);
            hits[0] = max(hits[0], x + 1);
            hits[1] = max(hits[1], w - x);
            hits[2] = max(hits[2], y + 1);
            hits[3] = max(hits[3], h - y);

            // Where that is on the image, which can be shown mirrored.
            const int ix = sprite->blit_flags & kBlitHorizontalFlip ? w - 1 - x : x;
            const int iy = sprite->blit_flags & kBlitVerticalFlip ? h - 1 - y : y;
            if (ix >= left[iy] && ix <= right[iy]) {
                hits[4] = max(hits[4], ix - left[iy] + 1);
                hits[5] = max(hits[5], right[iy] - ix + 1);
                result = 2;
            }
            if (iy >= top[ix] && iy <= bottom[ix]) {
                hits[6] = max(hits[6], iy - top[ix] + 1);
                hits[7] = max(hits[7], bottom[ix] - iy + 1);
                result = 2;
            }
        }
    }
    ClearSpecificTempMemory(left);

    for (int i = 0; i < 4; ++i) {
        if (hits[i] == (i < 2 ? w : h)) hits[i] = 0;
    }
    sprite_keep_nearer(&hits[4], &hits[5]);
    sprite_keep_nearer(&hits[6], &hits[7]);
    return result;
}

/**
 * Adds a sprite to the stack: at its top, with version 8's devices one of layer 0 under all of the
 * other layers. As there it is still drawn over them until they are drawn again, by SPRITE MOVE.
 */
static MmResult sprite_add_to_stack(MmSurface *sprite) {
    ON_FAILURE_RETURN(stack_push(&sprite_z_stack, sprite->id));
    if (sprite->layer != 0 || !sprite_like_version_8()) return kOk;
    const MmSurfaceId *base = (MmSurfaceId *) sprite_z_stack.storage;
    MmSurfaceId *place = (MmSurfaceId *) sprite_z_stack.top - 1;
    for (; place > base && graphics_surfaces[place[-1]].layer != 0; --place) place[0] = place[-1];
    *place = sprite->id;
    return kOk;
}

static inline MmResult sprite_show_internal(MmSurface *sprite, MmSurface *dst_surface, int x, int y,
                                            unsigned layer, int blit_flags, bool add_to_stack) {
    assert(add_to_stack || stack_contains(&sprite_z_stack, sprite->id));

    sprite->x = x;
    sprite->y = y;
    sprite->layer = layer;
    if (blit_flags != -1) sprite->blit_flags = (unsigned) blit_flags;
    ON_FAILURE_RETURN(sprite_update_background(sprite, dst_surface));
    if (add_to_stack) ON_FAILURE_RETURN(sprite_add_to_stack(sprite));
    ON_FAILURE_RETURN(sprite_render(sprite, dst_surface));
    sprite->type = kGraphicsSprite;
    return kOk;
}

MmResult sprite_show(MmSurface *sprite, MmSurface *dst_surface, int x, int y,
                     unsigned layer, int blit_flags) {
    if (sprite_all_hidden) return kSpritesAreHidden;
    if (sprite->type != kGraphicsSprite && sprite->type != kGraphicsInactiveSprite) {
        return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    if (dst_surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;

    // Hide already visible sprite.
    if (sprite->type == kGraphicsSprite) sprite_hide_internal(sprite, dst_surface);

    // printf("sprite_show #%d, %d, %d, layer = %d, flags = %x - surface %d\n",
    //        sprite->id, x, y, layer, blit_flags,
    //        graphics_current->id);

    ON_FAILURE_RETURN(sprite_show_internal(sprite, dst_surface, x, y, layer, blit_flags, true));
    return sprite_update_collisions(sprite);
}

MmResult sprite_show_safe(MmSurface *sprite, MmSurface *dst_surface, int x, int y,
                          unsigned layer, int blit_flags, bool ontop) {
    if (sprite->type == kGraphicsInactiveSprite) {
        return sprite_show(sprite, dst_surface, x, y, layer, blit_flags);
    }

    if (sprite_all_hidden) return kSpritesAreHidden;
    if (sprite->type != kGraphicsSprite) {
        return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    if (dst_surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (sprite_like_version_8() && (layer == 0) != (sprite->layer == 0)) ontop = true;

    // 1) Temporarily hide all sprites shown after this sprite.
    ON_FAILURE_RETURN(sprite_tmp_hide(sprite));

    // 2) Restore the background for this sprite.
    ON_FAILURE_RETURN(sprite_render_background(sprite, dst_surface));

    if (ontop) {
        // 4) Remove the sprite from the Z-order stack.
        ON_FAILURE_RETURN(stack_remove(&sprite_z_stack, sprite->id));
    } else {
        // 4) Properly show this sprite.
        ON_FAILURE_RETURN(sprite_show_internal(sprite, dst_surface, x, y, layer, blit_flags,
                                               false));
    }

    // 5) Restore sprites from step (1).
    ON_FAILURE_RETURN(sprite_tmp_restore());

    // 6) If ontop == true then properly show this sprite.
    if (ontop) ON_FAILURE_RETURN(sprite_show_internal(sprite, dst_surface, x, y, layer, blit_flags,
                                                      true));

    return sprite_update_collisions(sprite);
}

MmResult sprite_copy(MmSurface *sprite, MmSurfaceId first, int count) {
    if (sprite->type != kGraphicsSprite && sprite->type != kGraphicsInactiveSprite) {
        return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", sprite->id);
    }
    for (int i = 0; i < count; ++i) {
        if (graphics_surface_exists(first + i)) return kGraphicsSurfaceAlreadyExists;
    }
    for (int i = 0; i < count; ++i) {
        ON_FAILURE_RETURN(graphics_sprite_create(first + i, sprite->width, sprite->height));
        memcpy(graphics_surfaces[first + i].pixels, sprite->pixels,
               (size_t) sprite->width * sprite->height * sizeof(uint32_t));
    }
    return kOk;
}

MmResult sprite_swap(MmSurface *shown, MmSurface *hidden, MmSurface *dst_surface,
                     unsigned blit_flags) {
    if (sprite_all_hidden) return kSpritesAreHidden;
    if (shown->type != kGraphicsSprite) return kSpriteInactive;
    if (hidden->type == kGraphicsSprite) return mmresult_ex(kError, "New buffer already displayed");
    if (hidden->type != kGraphicsInactiveSprite) {
        return mmresult_ex(kGraphicsInvalidSprite, "Invalid sprite: %d", hidden->id);
    }
    if (shown->width != hidden->width || shown->height != hidden->height) {
        return kGraphicsSurfaceSizeMismatch;
    }
    if (!dst_surface || dst_surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;

    // The sprites above it are hidden meanwhile; the new one takes the place in the order.
    ON_FAILURE_RETURN(sprite_tmp_hide(shown));
    ON_FAILURE_RETURN(sprite_render_background(shown, dst_surface));
    ON_FAILURE_RETURN(stack_replace(&sprite_z_stack, shown->id, hidden->id));
    const int x = shown->x, y = shown->y;
    const unsigned layer = shown->layer;
    if (sprite_like_version_8()) {  // What the old one touched is no news to the new one.
        memcpy(hidden->sprite_collisions, shown->sprite_collisions, sizeof(hidden->sprite_collisions));
    }
    shown->x = shown->y = shown->next_x = shown->next_y = GRAPHICS_OFF_SCREEN;
    shown->layer = 0xFF;
    shown->type = kGraphicsInactiveSprite;
    ON_FAILURE_RETURN(sprite_show_internal(hidden, dst_surface, x, y, layer, blit_flags, false));
    ON_FAILURE_RETURN(sprite_tmp_restore());
    ON_FAILURE_RETURN(sprite_update_collisions(shown));
    return sprite_like_version_8() ? kOk : sprite_update_collisions(hidden);
}

MmResult sprite_set_transparent_colour(MmGraphicsColour colour) {
    CHECK_PARAM(colour >= 0);
    sprite_transparent_colour = colour;
    return kOk;
}

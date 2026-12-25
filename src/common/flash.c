/*-*****************************************************************************

MMBasic for Linux (MMB4L)

flash.c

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

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error.h"
#include "file.h"
#include "flash.h"
#include "streamio.h"
#include "utility.h"

/** Is the 'flash' module initialised */
static bool flash_initialised = false;

static char* flash_slots[FLASH_NUM_IMAGE_SLOTS];
static bool flash_slot_read[FLASH_NUM_IMAGE_SLOTS];  // has its file been read into memory ?
static size_t flash_ram_size[FLASH_NUM_RAM_SLOTS];  // the data in a RAM slot, which has no file

static MmResult flash_slot_path(unsigned index, char *path, size_t sz) {
    char name[16];
    snprintf(name, sizeof(name), "flash%u.bin", index + 1);
    ON_FAILURE_RETURN(file_get_config_dir(path, sz));
    return file_append_path(path, name, sz);
}

/** What the unused part of a slot reads as: erased flash, or a cleared RAM slot. */
static inline int flash_filler(unsigned index) {
    return index < FLASH_NUM_SLOTS ? 0xFF : 0x00;
}

int flash_data_size(unsigned index) {
    char path[STRINGSIZE];
    if (index >= FLASH_NUM_IMAGE_SLOTS) return 0;
    if (index >= FLASH_NUM_SLOTS) return (int) flash_ram_size[index - FLASH_NUM_SLOTS];
    if (FAILED(flash_slot_path(index, path, sizeof(path)))) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    (void) fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fclose(f);
    return size > 0 ? (int) size : 0;
}

MmResult flash_erase(unsigned index) {
    char path[STRINGSIZE];
    if (index >= FLASH_NUM_IMAGE_SLOTS) return kFlashInvalidIndex;
    if (index < FLASH_NUM_SLOTS) {
        ON_FAILURE_RETURN(flash_slot_path(index, path, sizeof(path)));
        errno = 0;
        if (remove(path) != 0 && errno != ENOENT) return errno;
    } else {
        flash_ram_size[index - FLASH_NUM_SLOTS] = 0;
    }
    if (flash_slots[index]) memset(flash_slots[index], flash_filler(index), FLASH_SLOT_SIZE);
    return kOk;
}

MmResult flash_init() {
    flash_initialised = true;
    return kOk;
}

MmResult flash_term() {
    if (!flash_initialised) return kOk;
    for (size_t i = 0; i < FLASH_NUM_IMAGE_SLOTS; ++i) {
        free(flash_slots[i]);
        flash_slots[i] = NULL;
        flash_slot_read[i] = false;
    }
    memset(flash_ram_size, 0, sizeof(flash_ram_size));
    flash_initialised = false;
    return kOk;
}

/** Gives a slot its memory, which is not needed before. */
static MmResult flash_allocate(unsigned index) {
    if (!flash_initialised) return kFlashModuleNotInitialised;
    if (index >= FLASH_NUM_IMAGE_SLOTS) return kFlashInvalidIndex;
    if (flash_slots[index]) return kOk;
    flash_slots[index] = malloc(FLASH_SLOT_SIZE);
    if (!flash_slots[index]) return kOutOfMemory;
    memset(flash_slots[index], flash_filler(index), FLASH_SLOT_SIZE);
    return kOk;
}

MmResult flash_get_addr(unsigned index, char **addr) {
    ON_FAILURE_RETURN(flash_allocate(index));
    if (index < FLASH_NUM_SLOTS && !flash_slot_read[index]) {
        char path[STRINGSIZE];
        ON_FAILURE_RETURN(flash_slot_path(index, path, sizeof(path)));
        FILE *f = fopen(path, "rb");
        if (f) {
            (void) fread(flash_slots[index], 1, FLASH_SLOT_SIZE, f);
            fclose(f);
        }
        flash_slot_read[index] = true;
    }
    *addr = flash_slots[index];
    return kOk;
}

MmResult flash_get_image(unsigned index, int *width, int *height, const uint8_t **pixels) {
    char *addr = NULL;
    ON_FAILURE_RETURN(flash_get_addr(index, &addr));
    uint32_t size[2];
    memcpy(size, addr, sizeof(size));
    // FLASH DISK LOAD can have put anything there.
    if (size[0] < 1 || size[0] > 3840 || size[1] < 1 || size[1] > 2160
            || (size[0] + 1) / 2 * size[1] + sizeof(size) > FLASH_SLOT_SIZE) {
        return mmresult_ex(kError, "Invalid Image");
    }
    *width = (int) size[0];
    *height = (int) size[1];
    if (pixels) *pixels = (const uint8_t *) addr + sizeof(size);
    return kOk;
}

MmResult flash_store(unsigned index, const void *data, size_t size) {
    ON_FAILURE_RETURN(flash_allocate(index));
    if (size == 0 || size > FLASH_SLOT_SIZE) return kFlashFileTooBig;
    if (index < FLASH_NUM_SLOTS) {
        char path[STRINGSIZE];
        ON_FAILURE_RETURN(flash_slot_path(index, path, sizeof(path)));
        errno = 0;
        FILE *f = fopen(path, "wb");
        bool ok = f && fwrite(data, 1, size, f) == size;
        if (f) ok = (fclose(f) == 0) && ok;
        if (!ok) return errno ? errno : kError;
    } else {
        flash_ram_size[index - FLASH_NUM_SLOTS] = size;
    }
    memcpy(flash_slots[index], data, size);
    memset(flash_slots[index] + size, flash_filler(index), FLASH_SLOT_SIZE - size);
    flash_slot_read[index] = true;
    return kOk;
}

MmResult flash_disk_load(unsigned index, const char *filename, bool overwrite) {
    (void) overwrite;  // cmd_flash.c has looked
    if (!flash_initialised) return kFlashModuleNotInitialised;
    if (index >= FLASH_NUM_IMAGE_SLOTS) return kFlashInvalidIndex;
    int fnbr = streamio_find_free();
    MmResult result = streamio_open(filename, "rb", fnbr);
    int size = -1;
    char *data = NULL;
    if (SUCCEEDED(result)) {
        size = streamio_lof(fnbr);
        if (size <= 0 || size > FLASH_SLOT_SIZE) result = kFlashFileTooBig;
    }
    if (SUCCEEDED(result)) {
        data = malloc(size);
        if (!data) result = kOutOfMemory;
    }
    if (SUCCEEDED(result)) {
        if (streamio_read(fnbr, data, size) == (size_t) size) {
            result = flash_store(index, data, size);
        } else {
            result = INTERNAL_FAULT;
        }
    }
    free(data);
    if (FAILED(result)) {
        (void) streamio_close(fnbr);
    } else {
        result = streamio_close(fnbr);
    }
    return result;
}

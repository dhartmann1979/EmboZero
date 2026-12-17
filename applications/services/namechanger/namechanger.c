#include "namechanger.h"
#include <furi_hal.h>
#include <furi_hal_version.h>
#include <cli/cli_vcp.h>
#include <bt/bt_service/bt.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>

#define TAG "NameChanger"

/* Stock Flipper Zero dolphin animations (they were shipped in sdcard/dolphin
 * before Embo replaced them). They are not moved along but removed. */
static const char* const embo_stock_dolphin[] = {
    "L1_Akira_128x64",        "L1_Boxing_128x64",          "L1_Cry_128x64",
    "L1_Doom_128x64",         "L1_Furippa1_128x64",        "L1_Kaiju_128x64",
    "L1_Laptop_128x51",       "L1_Leaving_sad_128x64",     "L1_Mad_fist_128x64",
    "L1_Mods_128x64",         "L1_My_dude_128x64",         "L1_Painting_128x64",
    "L1_Procrastinating_128x64", "L1_Read_books_128x64",   "L1_Recording_128x51",
    "L1_Sad_song_128x64",     "L1_Senpai_128x64",          "L1_Showtime_128x64",
    "L1_Sleep_128x64",        "L1_Waves_128x50",           "L2_Coding_in_the_shell_128x64",
    "L2_Dj_128x64",           "L2_Furippa2_128x64",        "L2_Hacking_pc_128x64",
    "L2_Secret_door_128x64",  "L2_Soldering_128x64",       "L2_Wake_up_128x64",
    "L3_Freedom_2_dolphins_128x64", "L3_Furippa3_128x64",  "L3_Hijack_radio_128x64",
    "L3_Intruder_alert_128x64", "L3_Lab_research_128x54",  "firstboot.bin",
};

static bool embo_is_stock_dolphin(const char* name) {
    for(size_t i = 0; i < COUNT_OF(embo_stock_dolphin); i++) {
        if(strcmp(name, embo_stock_dolphin[i]) == 0) return true;
    }
    return false;
}

#define EMBO_MIGRATE_MAX 96

void embo_sd_migrate(Storage* storage) {
    if(!storage || storage_sd_status(storage) != FSE_OK) return;
    if(!storage_dir_exists(storage, EMBO_SD_LEGACY_DIR)) return;
    storage_simply_mkdir(storage, EMBO_SD_DIR);

    /* Collect the names first: renaming while a directory is open is not
     * safe on every FS backend. */
    char(*names)[64] = malloc(EMBO_MIGRATE_MAX * 64);
    if(!names) return;
    size_t count = 0;
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, EMBO_SD_LEGACY_DIR)) {
        FileInfo info;
        char name[64];
        while(count < EMBO_MIGRATE_MAX && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            strlcpy(names[count++], name, 64);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);

    FuriString* src = furi_string_alloc();
    FuriString* dst = furi_string_alloc();
    size_t moved = 0, dropped = 0;
    for(size_t i = 0; i < count; i++) {
        furi_string_printf(src, "%s/%s", EMBO_SD_LEGACY_DIR, names[i]);
        furi_string_printf(dst, "%s/%s", EMBO_SD_DIR, names[i]);
        if(embo_is_stock_dolphin(names[i]) || strcmp(names[i], "manifest.txt") == 0 ||
           storage_common_exists(storage, furi_string_get_cstr(dst))) {
            /* stock dolphin, the old manifest (Embo brings its own) or
             * already present in /ext/embo: the old copy goes */
            storage_simply_remove_recursive(storage, furi_string_get_cstr(src));
            dropped++;
        } else if(storage_common_rename(storage, furi_string_get_cstr(src), furi_string_get_cstr(dst)) == FSE_OK) {
            moved++;
        }
    }
    furi_string_free(src);
    furi_string_free(dst);
    free(names);

    /* Only an empty folder is removed; anything that failed to move stays. */
    storage_simply_remove(storage, EMBO_SD_LEGACY_DIR);
    FURI_LOG_I(TAG, "SD migrated to /ext/embo: %u moved, %u dropped", (unsigned)moved, (unsigned)dropped);
}

static bool namechanger_init() {
    Storage* storage = furi_record_open(RECORD_STORAGE);

    // Kostil + velosiped = top ficha
    uint8_t timeout = 0;
    while(timeout < 11) {
        if(storage_sd_status(storage) == FSE_OK) break;
        furi_delay_ms(250);
        timeout++;
        /*if(timeout == 10) {
            // Failed to init namechanger, SD card not ready
            furi_record_close(RECORD_STORAGE);
            return false;
        }*/
    }

    embo_sd_migrate(storage);

    FuriString* str = furi_string_alloc();
    FlipperFormat* file = flipper_format_file_alloc(storage);

    bool res = false;

    do {
        uint32_t version;
        if(!flipper_format_file_open_existing(file, NAMECHANGER_PATH)) break;
        if(!flipper_format_read_header(file, str, &version)) break;
        if(furi_string_cmp_str(str, NAMECHANGER_HEADER)) break;
        if(version != NAMECHANGER_VERSION) break;

        if(!flipper_format_read_string(file, "Name", str)) break;
        // Check for size
        size_t temp_string_size = furi_string_size(str);
        if(temp_string_size > (size_t)8) break;
        if(temp_string_size < (size_t)2) break;

        // Check for forbidden characters
        const char* name_ptr = furi_string_get_cstr(str);
        bool chars_check_failed = false;

        for(; *name_ptr; ++name_ptr) {
            const char c = *name_ptr;
            if((c < '0' || c > '9') && (c < 'A' || c > 'Z') && (c < 'a' || c > 'z')) {
                chars_check_failed = true;
                break;
            }
        }

        if(chars_check_failed) break;

        // If all checks was good we can set the name.
        // NB: call furi_hal_version_set_name() directly with the string — it
        // copies the name into all live fields AND updates the Version custom
        // name via refresh_names(). Going through version_set_custom_name(NULL,
        // …) is a no-op (it early-returns on a NULL Version*), which used to
        // leave the name at the eFuse-derived default.
        furi_hal_version_set_name(furi_string_get_cstr(str));

        /* Optional shell color (added when NVS persistence moved to SD). Older
         * files without the field simply keep the default color. */
        uint32_t color;
        if(flipper_format_read_uint32(file, "Color", &color, 1)) {
            furi_hal_version_set_hw_color((FuriHalVersionColor)color);
        }

        res = true;
    } while(false);

    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(str);

    return res;
}

int32_t namechanger_on_system_start(void* p) {
    UNUSED(p);
    if(furi_hal_rtc_get_boot_mode() != FuriHalRtcBootModeNormal) {
        return 0;
    }

    // Wait for all required services to start and create their records
    uint8_t timeout = 0;
    while(!furi_record_exists(RECORD_CLI_VCP) || !furi_record_exists(RECORD_BT) ||
          !furi_record_exists(RECORD_STORAGE)) {
        timeout++;
        if(timeout > 250) {
            return 0;
        }
        furi_delay_ms(5);
    }

    // Hehe bad code now here, bad bad bad, very bad, bad example, dont take it, make it better

    if(namechanger_init()) {
        CliVcp* cli = furi_record_open(RECORD_CLI_VCP);
        cli_vcp_disable(cli);
        furi_delay_ms(2); // why i added delays here
        cli_vcp_enable(cli);
        furi_record_close(RECORD_CLI_VCP);

        furi_delay_ms(3);
        Bt* bt = furi_record_open(RECORD_BT);
        if(!bt_profile_restore_default(bt)) {
            //FURI_LOG_D(TAG, "Failed to touch bluetooth to name change");
        }
        furi_record_close(RECORD_BT);
        bt = NULL;
        furi_delay_ms(3);
    }

    return 0;
}

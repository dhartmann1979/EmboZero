#!/bin/sh
# Builds the PC harnesses (see README.md). SAN= to build without sanitizers.
set -e
cd "$(dirname "$0")"
R=$(cd ../../.. && pwd)
SAN=${SAN--fsanitize=address,undefined}
INC="-Istub -I$R/components/gui -I$R/components/gui/hd_canvas -I$R/components/gui/native_ui -I$R/components/assets -I$R/components -I$R/components/mlib -I$R/components/toolbox -I$R/components/input -I$R/components/gui/modules -I$R/components/furi_hal -I$R/components/notification -I$R/components/datetime"
CF="$SAN -fno-omit-frame-pointer -g -O1 -w -std=gnu11"
NUI="$R/components/gui/native_ui/nui.c $R/components/gui/native_ui/nui_list.c $R/components/gui/native_ui/nui_app.c $R/components/gui/native_ui/nui_dialog.c $R/components/gui/native_ui/nui_glyph.c $R/components/gui/native_ui/nui_assets.c $R/components/gui/hd_canvas/hdc_statusbar.c $R/components/gui/hd_canvas/hdc_app_fonts.c $R/components/assets/assets_icons.c $R/tools/native_ui/hd_host/fstring.c"
mkdir -p stub/lib && ln -sfn "$R/components/toolbox" stub/lib/toolbox
# 1) Settings > Theme with the real variable_item_list
gcc $CF $INC harness.c extra.c apply.c \
    $R/applications/settings/theme_settings/theme_settings_app.c \
    $R/applications/settings/theme_settings/theme_gallery.c \
    $R/applications/settings/theme_settings/theme_color_picker.c \
    $R/components/gui/modules/variable_item_list.c $R/components/toolbox/value_index.c \
    $NUI -o theme -lm -Wl,--unresolved-symbols=ignore-all
# 2) desktop screens (quick menu, Embo, USB storage): sources copied next to a
#    small desktop_i.h so they build without the whole desktop service
D=$R/applications/services/desktop
rm -rf build_desk && mkdir -p build_desk/views
cp desk/main.c desk/desktop_i.h build_desk/
cp $D/views/desktop_view_lock_menu.[ch] $D/views/desktop_view_embo.[ch] $D/views/desktop_view_usb_storage.[ch] \
   $D/views/desktop_events.h build_desk/views/
cp $D/embo_pet.h $D/embo_pet_icons.h $D/embo_pet_icons.c $D/embo_env.h $D/embo_env.c build_desk/
(cd build_desk && gcc $CF -I. $(echo $INC | sed 's#-Istub#-I../stub#') -DEMBO_ENV_HOST main.c views/*.c embo_pet_icons.c embo_env.c $R/components/gui/modules/button_menu.c $R/components/gui/modules/button_panel.c $R/components/toolbox/compress.c $R/components/gui/icon.c $R/components/heatshrink/heatshrink_decoder.c $R/components/heatshrink/heatshrink_encoder.c -I$R/components/heatshrink $NUI \
    -o ../desk_shots -lm -Wl,--unresolved-symbols=ignore-all)
echo built: theme desk_shots

# PC-Vorschau der nativen HD-Oberfläche im N8schicht-Design (siehe README.md)
R=$(abspath ../../..)
CFLAGS=-Istub -I$(R)/components/u8g2 -O1 -g -w -std=gnu11 -I../hd_host/stub -I$(R)/components/gui -I$(R)/components/gui/hd_canvas -I$(R)/components/gui/native_ui -I$(R)/components/assets -I$(R)/components -I$(R)/components/mlib -I$(R)/components/toolbox -I$(R)/components/input -I$(R)/components/datetime -I$(R)/components/gui/modules
SRC=$(R)/components/gui/native_ui/nui.c $(R)/components/gui/native_ui/nui_list.c $(R)/components/gui/native_ui/nui_app.c $(R)/components/gui/native_ui/nui_files.c $(R)/components/gui/native_ui/nui_dialog.c $(R)/components/gui/native_ui/nui_glyph.c $(R)/components/gui/native_ui/nui_assets.c $(R)/components/gui/hd_canvas/hdc_statusbar.c $(R)/components/gui/hd_canvas/hdc_app_fonts.c $(R)/components/assets/assets_icons.c
n8shots: n8shots.c mods.c toast_host.c $(SRC)
	gcc $(CFLAGS) -o $@ n8shots.c mods.c toast_host.c ../hd_host/fstring.c $(SRC) -lm -Wl,--unresolved-symbols=ignore-all

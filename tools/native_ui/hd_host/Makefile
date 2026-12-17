R=$(abspath ../../..)
CFLAGS=-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -O1 -g -w -std=gnu11 -Istub -I$(R)/components/gui -I$(R)/components/gui/hd_canvas -I$(R)/components/u8g2 -I$(R)/components/mlib -I$(R)/components/toolbox -I$(R)/components/heatshrink -I$(R)/components/assets -I$(R)/components -I$(R)/components/input -DU8G2_WITH_INTERSECTION
U8=$(filter-out $(R)/components/u8g2/u8g2_glue.c,$(wildcard $(R)/components/u8g2/*.c))
SRC=glue.c stubs2.c fstring.c $(R)/components/gui/canvas.c $(R)/components/gui/elements.c $(R)/components/gui/icon.c $(R)/components/gui/hd_canvas/hdc.c $(R)/components/gui/hd_canvas/hdc_fonts.c $(R)/components/gui/hd_canvas/hdc_app.c $(R)/components/toolbox/compress.c $(R)/components/heatshrink/heatshrink_decoder.c $(R)/components/heatshrink/heatshrink_encoder.c $(R)/components/assets/assets_icons.c $(U8)
hdhost: $(SRC) screens.c scr_dialog.c scr_popup.c scr_text.c scr_byte.c scr_app.c
	gcc $(CFLAGS) -o $@ $(SRC) screens.c scr_dialog.c scr_popup.c scr_text.c scr_byte.c scr_app.c -lm -Wl,--unresolved-symbols=ignore-all -Wl,--gc-sections -ffunction-sections

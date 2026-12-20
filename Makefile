TARGET = pixel_shader.elf
OBJS = main.o scene.o raster.o pixel_shader.o hud.o
CFLAGS += -Wall -Wextra -Wdouble-promotion -O2

.PHONY: all clean run cdi
.DELETE_ON_ERROR:
all: $(TARGET)

include $(KOS_BASE)/Makefile.rules

# 1 ピクセルごとに実行される部分だけ -O3 で最適化する。
raster.o pixel_shader.o: CFLAGS += -O3

$(TARGET): $(OBJS)
	kos-cc -o $@ $^

$(OBJS): pixel_shader.h
main.o scene.o raster.o: raster.h
main.o scene.o: scene.h
main.o hud.o: hud.h

run: $(TARGET)
	$(KOS_LOADER) $<

# DreamSDK の同梱ツールで MIL-CD (audio/data) を作る。
DISC_TOOLS = /opt/dreamsdk/tools/bdreams/tools
cdi: pixel_shader.cdi

build/disc/1ST_READ.BIN: $(TARGET)
	mkdir -p build/disc
	kos-objcopy -O binary $< build/pixel_shader.bin
	$(KOS_BASE)/utils/scramble/scramble build/pixel_shader.bin $@

build/IP.BIN: Makefile
	mkdir -p build
	$(KOS_BASE)/utils/makeip/makeip -f -g "DC PIXEL SHADER" -b 1ST_READ.BIN $@

pixel_shader.cdi: build/disc/1ST_READ.BIN build/IP.BIN
	$(DISC_TOOLS)/mkisofs -C 0,11702 -V DC_PIXEL_SHADER -G build/IP.BIN -o build/disc.iso build/disc
	$(DISC_TOOLS)/cdi4dc build/disc.iso $@

clean:
	$(RM) $(OBJS) $(TARGET) pixel_shader.cdi build/disc.iso build/IP.BIN \
	    build/pixel_shader.bin build/disc/1ST_READ.BIN

# ani3ds (ani-cli for New 3DS) -> build/ani3ds.{3dsx,cia}
# `make linux-test` builds the scraper test for the host.
DEVKITPRO ?= /opt/devkitpro
PREFIX    := $(DEVKITPRO)/devkitARM/bin/arm-none-eabi-
CC        := $(PREFIX)gcc
TOOLS     := $(DEVKITPRO)/tools/bin
MAKEROM   ?= /root/3ds-rc/tools/Project_CTR/makerom/bin/makerom
BANNERTOOL?= /root/3ds-rc/player/fourthtube/resource/tools/bannertool
FFMPEG    ?= /root/3ds-rc/player/ffmpeg-3ds
CABUNDLE  ?= /root/3ds-rc/netsurf/upstream/netsurf/resources/ca-bundle
OUT       := build

ARCH      := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS    := -std=gnu11 -O2 -g -ffunction-sections -fdata-sections $(ARCH) -D__3DS__ -DNDEBUG -D_GNU_SOURCE \
             -I$(DEVKITPRO)/libctru/include -I$(DEVKITPRO)/portlibs/3ds/include -Isrc -Ivp -I$(FFMPEG)/include \
             -Wall -Wno-unused-parameter -Wno-format-truncation
LDFLAGS   := -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections -Wl,--wrap=mbedtls_ssl_handshake -Wl,-Map,$(OUT)/ani3ds.map \
             -L$(DEVKITPRO)/portlibs/3ds/lib -L$(DEVKITPRO)/libctru/lib
LIBS      := -L$(FFMPEG)/lib -lavformat -lavcodec -lswresample -lavutil -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lturbojpeg -lpng16 -lz -lcitro2d -lcitro3d -lctru -lm

SRC       := src/main3ds.c src/tls_check.c src/gui.c src/gx.c src/img.c src/net.c src/js.c src/scrape.c src/subs.c src/overlay.c src/letter.c src/panel.c src/aniskip.c src/download.c src/download_power.c src/download_hls.c src/download_pack.c src/download_store.c vp/vp.c vp/vp_net.c
OBJ       := $(patsubst %.c,$(OUT)/%.o,$(notdir $(SRC)))
vpath %.c src vp

all: $(OUT)/ani3ds.3dsx $(OUT)/ani3ds.cia

$(OUT)/%.o: %.c $(wildcard src/*.h vp/*.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/ani3ds.elf: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)

$(OUT)/romfs/ca-bundle: $(CABUNDLE)
	@mkdir -p $(OUT)/romfs
	cp $< $@

$(OUT)/ani3ds.smdh: 3ds/icon.png
	$(TOOLS)/smdhtool --create "ani3ds" "ani-cli for the New 3DS" "ani3ds" $< $@

$(OUT)/ani3ds.bnr: 3ds/banner.png 3ds/silence.wav
	$(BANNERTOOL) makebanner -i 3ds/banner.png -a 3ds/silence.wav -o $@

$(OUT)/ani3ds.3dsx: $(OUT)/ani3ds.elf $(OUT)/ani3ds.smdh $(OUT)/romfs/ca-bundle
	$(TOOLS)/3dsxtool $< $@ --smdh=$(OUT)/ani3ds.smdh --romfs=$(OUT)/romfs

$(OUT)/ani3ds.cia: $(OUT)/ani3ds.elf $(OUT)/ani3ds.smdh $(OUT)/ani3ds.bnr $(OUT)/romfs/ca-bundle 3ds/ani3ds.rsf
	cd $(OUT) && $(MAKEROM) -f cia -elf ani3ds.elf -rsf "$(abspath 3ds/ani3ds.rsf)" -icon ani3ds.smdh -banner ani3ds.bnr -o ani3ds.cia

linux-test:
	@mkdir -p $(OUT)
	gcc -O1 -g -Wall -Wextra -Isrc -o $(OUT)/download-retry-test test/test_download_retry.c
	$(OUT)/download-retry-test
	gcc -O1 -g -Wall -Wextra -Isrc -o $(OUT)/download-pack-test test/test_download_pack.c src/download_pack.c -lz
	$(OUT)/download-pack-test
	gcc -O1 -g -Wall -Wextra -Isrc -o $(OUT)/download-index-test test/test_download_index.c -lz
	$(OUT)/download-index-test
	gcc -O1 -g -Wall -Wextra -Isrc -o $(OUT)/download-rate-test test/test_download_rate.c
	$(OUT)/download-rate-test
	gcc -O1 -g -Wall -Wextra -Itest/power -Isrc -o $(OUT)/download-power-test test/test_download_power.c src/download_power.c
	$(OUT)/download-power-test
	gcc -O1 -g -Wall -Wextra -DANI3DS_TEST_LEGACY_MCU -Itest/power -Isrc -o $(OUT)/download-power-legacy-test test/test_download_power.c src/download_power.c
	$(OUT)/download-power-legacy-test
	gcc -O1 -g -Wall -Wextra -Wno-unused-parameter -Isrc -o $(OUT)/update-test test/test_update.c src/net.c -lcurl -lpthread
	$(OUT)/update-test
	gcc -O1 -g -Wall -Wextra -Isrc -DDOWNLOAD_DIR='"/tmp/ani3ds-download-store-test"' -o $(OUT)/download-store-test test/test_download_store.c src/download_store.c src/download_pack.c src/aniskip.c src/js.c -lm -lz
	$(OUT)/download-store-test
	gcc -O1 -g -Wall -Wextra -Isrc -o $(OUT)/aniskip-test test/test_aniskip.c src/aniskip.c src/js.c -lm
	$(OUT)/aniskip-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/player-features-test test/test_player_features.c src/subs.c
	$(OUT)/player-features-test
	gcc -O1 -g -Wall -Wextra -Itest/stubs -o $(OUT)/overlay-test test/test_overlay.c src/overlay.c
	$(OUT)/overlay-test
	gcc -O1 -g -Wall -Wno-unused-parameter -Isrc -o $(OUT)/t test/test_linux.c src/net.c src/js.c src/scrape.c src/subs.c -lcurl -lpthread
	gcc -O1 -g -Wall -Wno-unused-parameter -Isrc -o $(OUT)/th test/test_home.c src/net.c src/js.c src/scrape.c -lcurl -lpthread
	gcc -O1 -g -Wall -Wno-unused-parameter -Isrc -o $(OUT)/ts test/test_search.c src/net.c src/js.c src/scrape.c -lcurl -lpthread
	gcc -O1 -g -Wall -o $(OUT)/net-retry-test test/test_net_retry.c
	gcc -O1 -g -Wall -ffunction-sections -fdata-sections -Isrc -Wl,--gc-sections -o $(OUT)/source-pick-test test/test_source_pick.c src/scrape.c -lcurl
	$(OUT)/net-retry-test
	$(OUT)/source-pick-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/video-watchdog-test test/test_video_watchdog.c -lm
	$(OUT)/video-watchdog-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/playback-sync-test test/test_playback_sync.c -lm
	$(OUT)/playback-sync-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/h264-access-test test/test_h264_access.c
	$(OUT)/h264-access-test
	gcc -O1 -g -Wall -Wextra -Itest/stubs -o $(OUT)/mvd-render-test test/test_mvd_render.c
	$(OUT)/mvd-render-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/audio-prebuffer-test test/test_audio_prebuffer.c
	$(OUT)/audio-prebuffer-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/avcc-test test/test_avcc.c
	$(OUT)/avcc-test
	gcc -O1 -g -Wall -Wextra -o $(OUT)/http-range-test test/test_http_range.c
	$(OUT)/http-range-test

clean:
	rm -rf $(OUT)
.PHONY: all clean linux-test

PREFIX   = arm-none-eabi-
CC       = $(PREFIX)gcc
OBJCOPY  = $(PREFIX)objcopy

BUILD_DIR = build

# Versión de firmware. La parte manual se bumpea acá; el hash de git y la fecha
# los pone el Makefile, porque un número de versión que hay que acordarse de
# subir miente y el hash no.
FW_VERSION := 0.5
FW_GIT     := $(shell git rev-parse --short HEAD 2>/dev/null || echo nogit)
# El "+" marca cambios sin commitear EN EL FIRMWARE: acotado a este directorio,
# porque el repo tiene también KiCad y la nota, que se tocan por su cuenta.
FW_DIRTY   := $(shell git diff --quiet HEAD -- . 2>/dev/null || echo +)
FW_DATE    := $(shell date +%Y-%m-%d)

TP = third_party

CFLAGS = -mcpu=cortex-m3 -mthumb -Os -g -Wall
CFLAGS += -DSTM32F103xB
# Los mismos specs al compilar que al linkear: si no, los headers son los de
# newlib completa (struct _reent de 320 B) y la biblioteca es newlib-nano
# (76 B), y FreeRTOS inicializa el _reent de cada tarea con el layout ajeno.
CFLAGS += --specs=nano.specs
CFLAGS += -ffunction-sections -fdata-sections
CFLAGS += -MMD -MP
CFLAGS += -Isrc -Isrc/app -Isrc/drivers -ICMSIS -I$(BUILD_DIR)
CFLAGS += -I$(TP)/FreeRTOS/include -I$(TP)/FreeRTOS/portable/GCC/ARM_CM3
CFLAGS += -I$(TP)/scpi-parser/inc -I$(TP)/scpi-parser/src
# scpi-parser convierte floats con su propio dtostre, no con snprintf
CFLAGS += -DUSE_CUSTOM_DTOSTRE=1
CFLAGS += -I$(TP)/ssd1306
# TinyUSB 0.21.0 recortado (CDC device + driver fsdev del F1), ver su README
TUSB = $(TP)/tinyusb/src
CFLAGS += -I$(TUSB)

# Sin -u _printf_float: los números se formatean con app/fmt.c
LDFLAGS  = -T ld/STM32F103XB_FLASH.ld -nostartfiles
LDFLAGS += --specs=nosys.specs     # nano.specs ya viene en CFLAGS, que también se pasa al linkear
LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/app.map
LDFLAGS += -lm

SRCS  = CMSIS/startup_stm32f103xb.s \
        CMSIS/system_stm32f1xx.c \
        CMSIS/syscalls.c
SRCS += $(wildcard src/*.c src/app/*.c src/drivers/*.c)
SRCS += $(TP)/ssd1306/ssd1306.c \
        $(TP)/ssd1306/ssd1306_fonts.c
SRCS += $(wildcard $(TP)/scpi-parser/src/*.c)
SRCS += $(TUSB)/tusb.c \
        $(TUSB)/common/tusb_fifo.c \
        $(TUSB)/device/usbd.c \
        $(TUSB)/class/cdc/cdc_device.c \
        $(TUSB)/portable/st/stm32_fsdev/dcd_stm32_fsdev.c \
        $(TUSB)/portable/st/stm32_fsdev/fsdev_common.c
SRCS += $(TP)/FreeRTOS/list.c \
        $(TP)/FreeRTOS/queue.c \
        $(TP)/FreeRTOS/tasks.c \
        $(TP)/FreeRTOS/portable/GCC/ARM_CM3/port.c

OBJS  = $(addprefix $(BUILD_DIR)/,$(SRCS:.c=.o))
OBJS := $(OBJS:.s=.o)
DEPS  = $(OBJS:.o=.d)

ELF = $(BUILD_DIR)/app.elf
BIN = $(BUILD_DIR)/app.bin
HEX = $(BUILD_DIR)/app.hex

all: $(ELF) $(BIN) $(HEX)

# Cabecera de versión generada. Se reescribe sólo si cambió el contenido, así
# no fuerza recompilaciones al vacío, pero el hash nunca queda viejo.
VERSION_H = $(BUILD_DIR)/fw_version.h
.PHONY: FORCE
FORCE:
$(VERSION_H): FORCE
	@mkdir -p $(dir $@)
	@printf '/* Generado por el Makefile: no editar, no versionar. */\n' > $@.tmp
	@printf '#ifndef FW_VERSION_H\n#define FW_VERSION_H\n' >> $@.tmp
	@printf '#define FW_VERSION     "%s"\n' '$(FW_VERSION)' >> $@.tmp
	@printf '#define FW_GIT         "%s"\n' '$(FW_GIT)$(FW_DIRTY)' >> $@.tmp
	@printf '#define FW_BUILD_DATE  "%s"\n' '$(FW_DATE)' >> $@.tmp
	@printf '#define FW_VERSION_STR FW_VERSION "+" FW_GIT\n' >> $@.tmp
	@printf '#endif\n' >> $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp

$(OBJS): $(VERSION_H)

# Regla para C
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# Regla para ensamblador
$(BUILD_DIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) -c -mcpu=cortex-m3 -mthumb -o $@ $<

$(ELF): $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)
	@$(PREFIX)size $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

flash: $(ELF)
	openocd -f interface/stlink.cfg -c "reset_config none" -f target/stm32f1x.cfg -c "program $(ELF) verify reset exit"

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)

.PHONY: all clean flash
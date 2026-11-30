PREFIX   = arm-none-eabi-
CC       = $(PREFIX)gcc
OBJCOPY  = $(PREFIX)objcopy

BUILD_DIR = build

# Versión de firmware. La parte manual se bumpea acá; el hash de git y la fecha
# los pone el Makefile, porque un número de versión que hay que acordarse de
# subir miente y el hash no.
FW_VERSION := 0.3
FW_GIT     := $(shell git rev-parse --short HEAD 2>/dev/null || echo nogit)
# El "+" marca cambios sin commitear EN EL FIRMWARE: acotado a este directorio,
# porque el repo tiene también KiCad y la nota, que se tocan por su cuenta.
FW_DIRTY   := $(shell git diff --quiet HEAD -- . 2>/dev/null || echo +)
FW_DATE    := $(shell date +%Y-%m-%d)

CFLAGS = -mcpu=cortex-m3 -mthumb -Os -g -Wall
CFLAGS += -Isrc -I. -ICMSIS -I$(BUILD_DIR)
CFLAGS += -IFreeRTOS/include -IFreeRTOS/portable/GCC/ARM_CM3
CFLAGS += -Isrc/uartConfig -Isrc/uartConfig/parser -Isrc/uartConfig/scpi -Isrc/adcConfig -Isrc/oledConfig -Isrc/encoderConfig -Isrc/dacConfig -Isrc/fanConfig
CFLAGS += -DSTM32F103xB
CFLAGS += -ffunction-sections -fdata-sections
CFLAGS += -MMD -MP

LDFLAGS  = -T ld/STM32F103XB_FLASH.ld -nostartfiles
LDFLAGS += --specs=nano.specs --specs=nosys.specs
LDFLAGS += -u _printf_float
LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/app.map
LDFLAGS += -lm

SRCS = CMSIS/startup_stm32f103xb.s \
       CMSIS/system_stm32f1xx.c \
       CMSIS/syscalls.c \
       src/main.c \
       src/encoderConfig/encoder_init.c \
       src/adcConfig/adc_init.c \
       src/dacConfig/dac_init.c \
       src/fanConfig/fan_init.c \
       src/wdgConfig/wdg_init.c \
       src/oledConfig/i2c.c \
       src/oledConfig/ssd1306.c \
       src/oledConfig/ssd1306_fonts.c \
       src/oledConfig/systick.c \
       src/oledConfig/oled_init.c \
       src/uartConfig/initUart.c \
       src/uartConfig/scpi_commands.c \
       src/uartConfig/scpi_task.c \
       src/uartConfig/parser/error.c \
       src/uartConfig/parser/expression.c \
       src/uartConfig/parser/fifo.c \
       src/uartConfig/parser/ieee488.c \
       src/uartConfig/parser/lexer.c \
       src/uartConfig/parser/minimal.c \
       src/uartConfig/parser/parser.c \
       src/uartConfig/parser/units.c \
       src/uartConfig/parser/utils.c \
       FreeRTOS/list.c \
       FreeRTOS/queue.c \
       FreeRTOS/tasks.c \
       FreeRTOS/timers.c \
       FreeRTOS/portable/MemMang/heap_4.c \
       FreeRTOS/portable/GCC/ARM_CM3/port.c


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
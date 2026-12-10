# TinyUSB (recortado)

Copia parcial de [TinyUSB](https://github.com/hathach/tinyusb), tag `0.21.0`
(commit `dae3f9a366bfcddbf9dcf1b48d7500286a849539`), licencia MIT (`LICENSE`).

Solo están los archivos que usa el firmware: núcleo (`tusb.c`, `common/`,
`device/`), OSAL de FreeRTOS, clase CDC device y el driver `stm32_fsdev` del
STM32F1. La configuración propia está en `src/drivers/tusb_config.h`.

## Actualizar

```bash
git clone --depth 1 --branch <tag> https://github.com/hathach/tinyusb.git /tmp/tusb
cd /tmp/tusb/src
D=<repo>/stm32/third_party/tinyusb/src
cp tusb.c tusb.h tusb_option.h $D/
cp -r common device $D/
cp osal/osal.h osal/osal_freertos.h osal/osal_none.h $D/osal/
cp class/cdc/cdc.h class/cdc/cdc_device.[ch] $D/class/cdc/
cp portable/st/stm32_fsdev/{dcd_stm32_fsdev.c,fsdev_common.c,fsdev_common.h,fsdev_stm32.h} $D/portable/st/stm32_fsdev/
```

Si en la versión nueva se agregó o renombró algún archivo, el linker lo avisa
(referencia indefinida): sumarlo a `TUSB_SRCS` en el Makefile.

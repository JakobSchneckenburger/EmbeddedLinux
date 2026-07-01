# mydriver Usage Guide

## Note on Device Tree Adjustment

For the board, the heartbeat must be disabled in order to use the green LED.
This is done in stm32mp157c-emstamp-argon.dsi.

```dts
led: gpio_leds {
    compatible = "gpio-leds";
    status = "disabled";
    green {
        label = "heartbeat";
        gpios = <&gpioa 14 GPIO_ACTIVE_LOW>;
        linux,default-trigger = "heartbeat";
        default-state = "on";
    };
};
```

## Module Parameters

The driver supports two parameters when loading:

- `led_green="on"` or `led_green="off"`
- `led_red="on"` or `led_red="off"`

Example:

```bash
modprobe mydriver led_green=on led_red=off
```

The LEDs are then controlled directly by the kernel thread, so you can only see from the output whether it worked. Here is an example output:

```text
root@emsbc-argon:~# modprobe mydriver led_red="on"
[ 1763.263037] mydriver: module is from the staging directory, the quality is unknown, you have been warned.
[ 1763.272728] mydriver: init
[ 1763.274864] mydriver: initial led_green=off led_red=on
[ 1763.283587] mydriver: init successful
```

## Char Device

The driver automatically creates a character device entry at:

- `/dev/mydriver`

### Reading from `/dev/mydriver`

```bash
cat /dev/mydriver
```

The driver returns a text string with at least 100 characters.

### Writing to `/dev/mydriver`

```bash
echo "Hello MyDriver" > /dev/mydriver
```

### Partial Read

Example for 50 characters:

```bash
dd if=/dev/mydriver bs=1 count=50 2>/dev/null
```

Then 60 characters starting from offset 50:

```bash
dd if=/dev/mydriver bs=1 skip=50 count=60 2>/dev/null
```

## SysFS Interface

The driver exports the following SysFS attributes under `/sys/class/mydriver/mydriver/`:

- `led_green`
- `led_red`
- `blink_period_green`
- `blink_period_red`

### Query Status

```bash
cat /sys/class/mydriver/mydriver/led_green
cat /sys/class/mydriver/mydriver/led_red
```

### Turn LEDs On/Off

```bash
echo on > /sys/class/mydriver/mydriver/led_green
echo off > /sys/class/mydriver/mydriver/led_red
```

### Set Blink Period

The values are given in milliseconds. A period of `1000` means 500 ms on and 500 ms off.

Examples:

```bash
echo 1000 > /sys/class/mydriver/mydriver/blink_period_green
echo 500 > /sys/class/mydriver/mydriver/blink_period_red
```

## IOCTL

The driver provides an IOCTL interface for LED control.

### Commands

`set` and `get`; the first number is `0` for the green LED and `1` for the red LED. The second number is `0` for off and `1` for on.

### Examples

- Turn the green LED on:

```bash
./test_ioctl set 0 1
```

- Turn the red LED off:

```bash
./test_ioctl set 1 0
```

- Query the status of the green LED:

```bash
./test_ioctl get 0
```

## Kernel Thread

The driver creates two kernel threads, one per LED.

- Default period: `1000` ms
- Behavior: 500 ms on, 500 ms off

Control is performed through the corresponding SysFS attributes:

- `blink_period_green`
- `blink_period_red`


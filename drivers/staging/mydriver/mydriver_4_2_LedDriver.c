#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/module.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver with GPIO LED control");

/*
gpioa: gpio@50002000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 0 16>;
	};

	gpiob: gpio@50003000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 16 16>;
	};

	gpioc: gpio@50004000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 32 16>;
	};

	gpiod: gpio@50005000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 48 16>;
	};

	gpioe: gpio@50006000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 64 16>;
	};

	gpiof: gpio@50007000 {
		status = "okay";
		ngpios = <16>;
		gpio-ranges = <&pinctrl 0 80 16>;
	};


	GPIOA14 = 14
	GPIOA13 = 13
	GPIOE7 = 64 + 7 = 71
	GPIOF12 = 80 + 12 = 92
*/

enum LED_GPIO_NUM {
	MYDRIVER_LED_CENTRAL_GREEN = 14,
	MYDRIVER_LED_CENTRAL_RED = 13,
	MYDRIVER_LED_SIDE_GREEN = 71,
	MYDRIVER_LED_SIDE_RED = 92,
	MYDRIVER_LED_MAX,
};

static bool led_requested[MYDRIVER_LED_MAX];

static char* led_central_green = "off";
static char* led_central_red = "off";
static char* led_side_green = "off";
static char* led_side_red = "off";

module_param_named(central_green, led_central_green, charp, 0644);
MODULE_PARM_DESC(central_green,
		 "on or off for the central green LED (set this on load)");

module_param_named(central_red, led_central_red, charp, 0644);
MODULE_PARM_DESC(central_red,
		 "on or off for the central red LED (set this on load)");

module_param_named(side_green, led_side_green, charp, 0644);
MODULE_PARM_DESC(side_green,
		 "on or off for the side green LED (set this on load)");

module_param_named(side_red, led_side_red, charp, 0644);
MODULE_PARM_DESC(side_red,
		 "on or off for the side red LED (set this on load)");

static void mydriver_led_set(unsigned int gpio, bool on)
{
	if (!gpio_is_valid(gpio))
		return;

	gpio_set_value(gpio, on ? 1 : 0);
}

static int mydriver_led_request(unsigned int gpio, const char *name)
{
	int ret;

	if (!gpio_is_valid(gpio))
		return -EINVAL;

	//request the GPIO that only this driver can use this gpio
	ret = gpio_request(gpio, name);
	if (ret) {
		pr_err("mydriver: cannot request GPIO %u for %s: %d\n",
			gpio, name, ret);
		return ret;
	}

	//set the gpio as output and set it to off
	ret = gpio_direction_output(gpio, 0);
	if (ret) {
		pr_err("mydriver: cannot set GPIO %u as output: %d\n",
			gpio, ret);
		gpio_free(gpio);
		return ret;
	}

	pr_info("mydriver: GPIO %u (%s) configured as output\n", gpio, name);
	return 0;
}

static int __init mydriver_init(void)
{
	int i = 0;

	pr_info("mydriver: init\n");

	if(!gpio_is_valid(MYDRIVER_LED_CENTRAL_GREEN) ||
	   !gpio_is_valid(MYDRIVER_LED_CENTRAL_RED) ||
	   !gpio_is_valid(MYDRIVER_LED_SIDE_GREEN) ||
	   !gpio_is_valid(MYDRIVER_LED_SIDE_RED)) {
		pr_err("mydriver: one or more LED GPIOs are invalid\n");
		return -EINVAL;
	}

	if (mydriver_led_request(MYDRIVER_LED_CENTRAL_GREEN, "central-green-led") == 0)
		led_requested[MYDRIVER_LED_CENTRAL_GREEN] = true;
	if (mydriver_led_request(MYDRIVER_LED_CENTRAL_RED, "central-red-led") == 0)
		led_requested[MYDRIVER_LED_CENTRAL_RED] = true;
	if (mydriver_led_request(MYDRIVER_LED_SIDE_GREEN, "side-green-led") == 0)
		led_requested[MYDRIVER_LED_SIDE_GREEN] = true;
	if (mydriver_led_request(MYDRIVER_LED_SIDE_RED, "side-red-led") == 0)
		led_requested[MYDRIVER_LED_SIDE_RED] = true;


	//! Low Active LEDs
	
	if(led_requested[MYDRIVER_LED_CENTRAL_GREEN]){
		if(strcmp(led_central_green, "on") == 0) {
			mydriver_led_set(MYDRIVER_LED_CENTRAL_GREEN, false);
			pr_info("mydriver: set led_central_green on");
		}
		else
		{
			mydriver_led_set(MYDRIVER_LED_CENTRAL_GREEN, true);
			pr_info("mydriver: set led_central_green off");
		}
	}

	if(led_requested[MYDRIVER_LED_CENTRAL_RED]){
		if(strcmp(led_central_red, "on") == 0) {
			mydriver_led_set(MYDRIVER_LED_CENTRAL_RED, false);
			pr_info("mydriver: set led_central_red on");
		}
		else
		{
			mydriver_led_set(MYDRIVER_LED_CENTRAL_RED, true);
			pr_info("mydriver: set led_central_red off");
		}
	}

	if(led_requested[MYDRIVER_LED_SIDE_GREEN]){
		if(strcmp(led_side_green, "on") == 0) {
			mydriver_led_set(MYDRIVER_LED_SIDE_GREEN, false);
			pr_info("mydriver: set led_side_green on");
		}
		else
		{
			mydriver_led_set(MYDRIVER_LED_SIDE_GREEN, true);
			pr_info("mydriver: set led_side_green off");
		}
	}

	if(led_requested[MYDRIVER_LED_SIDE_RED]){
		if(strcmp(led_side_red, "on") == 0) {
			mydriver_led_set(MYDRIVER_LED_SIDE_RED, false);
			pr_info("mydriver: set led_side_red on");
		}
		else
		{
			mydriver_led_set(MYDRIVER_LED_SIDE_RED, true);
			pr_info("mydriver: set led_side_red off");
		}
	}

	

	return 0;
}

static void __exit mydriver_exit(void)
{
	int i;


	// Turn Low Active LEDs off
	if (led_requested[MYDRIVER_LED_CENTRAL_GREEN]) {
		mydriver_led_set(MYDRIVER_LED_CENTRAL_GREEN, true);
		gpio_free(MYDRIVER_LED_CENTRAL_GREEN);
	}
	if (led_requested[MYDRIVER_LED_CENTRAL_RED]) {
		mydriver_led_set(MYDRIVER_LED_CENTRAL_RED, true);
		gpio_free(MYDRIVER_LED_CENTRAL_RED);
	}
	if (led_requested[MYDRIVER_LED_SIDE_GREEN]) {
		mydriver_led_set(MYDRIVER_LED_SIDE_GREEN, true);
		gpio_free(MYDRIVER_LED_SIDE_GREEN);
	}
	if (led_requested[MYDRIVER_LED_SIDE_RED]) {
		mydriver_led_set(MYDRIVER_LED_SIDE_RED, true);
		gpio_free(MYDRIVER_LED_SIDE_RED);
	}

	pr_info("mydriver: exit\n");
}

module_init(mydriver_init);
module_exit(mydriver_exit);

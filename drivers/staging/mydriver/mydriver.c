#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/string.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver with GPIO LED control");

#define DEVICE_NAME "mydriver"
#define CLASS_NAME "mydriver"

static struct class *mydriverClass = NULL;
static struct device *mydriverDevice = NULL;

static int led_green_state;
static int led_red_state;

enum mydriver_led_gpio {
    /* LED pin mapping for this board */
    MYDRIVER_LED_GREEN = 14, /* PA14 */
    MYDRIVER_LED_RED = 13,   /* PA13 */
};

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

    ret = gpio_request(gpio, name);
    if (ret) {
        pr_err("mydriver: cannot request GPIO %u for %s: %d", gpio, name, ret);
        return ret;
    }

    ret = gpio_direction_output(gpio, 1);
    if (ret) {
        pr_err("mydriver: cannot set GPIO %u as output: %d", gpio, ret);
        gpio_free(gpio);
        return ret;
    }

    return 0;
}

static ssize_t led_green_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%s", led_green_state ? "on" : "off");
}

static ssize_t led_green_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_green_state = 1;
        mydriver_led_set(MYDRIVER_LED_GREEN, false); /* low active */
    } else if (sysfs_streq(buf, "off")) {
        led_green_state = 0;
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
    } else {
        return -EINVAL;
    }

    return count;
}

static ssize_t led_red_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%s", led_red_state ? "on" : "off");
}

static ssize_t led_red_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_red_state = 1;
        mydriver_led_set(MYDRIVER_LED_RED, false); /* low active */
    } else if (sysfs_streq(buf, "off")) {
        led_red_state = 0;
        mydriver_led_set(MYDRIVER_LED_RED, true);
    } else {
        return -EINVAL;
    }

    return count;
}

static DEVICE_ATTR(led_green, 0664, led_green_show, led_green_store);
static DEVICE_ATTR(led_red, 0664, led_red_show, led_red_store);

static int __init mydriver_init(void)
{
    int ret;

    pr_info("mydriver: init");

    mydriverClass = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(mydriverClass)) {
        pr_err("mydriver: class creation failed");
        return PTR_ERR(mydriverClass);
    }

    mydriverDevice = device_create(mydriverClass, NULL, MKDEV(0, 0), NULL, DEVICE_NAME);
    if (IS_ERR(mydriverDevice)) {
        pr_err("mydriver: device creation failed");
        ret = PTR_ERR(mydriverDevice);
        class_destroy(mydriverClass);
        return ret;
    }

    ret = device_create_file(mydriverDevice, &dev_attr_led_green);
    if (ret) {
        pr_err("mydriver: cannot create led_green sysfs entry");
        device_destroy(mydriverClass, MKDEV(0, 0));
        class_destroy(mydriverClass);
        return ret;
    }

    ret = device_create_file(mydriverDevice, &dev_attr_led_red);
    if (ret) {
        pr_err("mydriver: cannot create led_red sysfs entry");
        device_remove_file(mydriverDevice, &dev_attr_led_green);
        device_destroy(mydriverClass, MKDEV(0, 0));
        class_destroy(mydriverClass);
        return ret;
    }

    ret = mydriver_led_request(MYDRIVER_LED_GREEN, "mydriver-green-led");
    if (ret)
        pr_warn("mydriver: green LED GPIO not available");

    ret = mydriver_led_request(MYDRIVER_LED_RED, "mydriver-red-led");
    if (ret)
        pr_warn("mydriver: red LED GPIO not available");

    led_green_state = 0;
    led_red_state = 0;
    mydriver_led_set(MYDRIVER_LED_GREEN, true);
    mydriver_led_set(MYDRIVER_LED_RED, true);

    pr_info("mydriver: init successful");
    return 0;
}

static void __exit mydriver_exit(void)
{
    device_remove_file(mydriverDevice, &dev_attr_led_red);
    device_remove_file(mydriverDevice, &dev_attr_led_green);
    device_destroy(mydriverClass, MKDEV(0, 0));
    class_destroy(mydriverClass);

    if (gpio_is_valid(MYDRIVER_LED_GREEN)) {
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
        gpio_free(MYDRIVER_LED_GREEN);
    }

    if (gpio_is_valid(MYDRIVER_LED_RED)) {
        mydriver_led_set(MYDRIVER_LED_RED, true);
        gpio_free(MYDRIVER_LED_RED);
    }

    pr_info("mydriver: exit driver");
}

module_init(mydriver_init);
module_exit(mydriver_exit);

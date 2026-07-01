#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/string.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/sysfs.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver");

#define DEVICE_NAME "mydriver"
#define CLASS_NAME "mydriver"

struct mydriver_blink_ctx {
    unsigned int gpio;
    unsigned int period_ms;
    int *state;
    struct task_struct *thread;
    const char *name;
};

static struct class *mydriverClass = NULL;
static struct device *mydriverDevice = NULL;

static int led_green_state;
static int led_red_state;

static struct mydriver_blink_ctx green_ctx;
static struct mydriver_blink_ctx red_ctx;

enum mydriver_led_gpio {
    // LED pin mapping for this board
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

static void mydriver_blink_stop(struct mydriver_blink_ctx *ctx)
{
    if (!ctx->thread)
        return;

    kthread_stop(ctx->thread);
    ctx->thread = NULL;
}

static int mydriver_blink_thread(void *data)
{
    struct mydriver_blink_ctx *ctx = data;
    unsigned int half_period;

    while (!kthread_should_stop()) {
        half_period = ctx->period_ms / 2;
        if (!half_period)
            half_period = 1;

        mydriver_led_set(ctx->gpio, false);
        if (ctx->state)
            *(ctx->state) = 1;

        if (kthread_should_stop())
            break;

        msleep(half_period);

        if (kthread_should_stop())
            break;

        mydriver_led_set(ctx->gpio, true);
        if (ctx->state)
            *(ctx->state) = 0;

        if (kthread_should_stop())
            break;

        msleep(half_period);
    }

    return 0;
}

static void mydriver_blink_start(struct mydriver_blink_ctx *ctx)
{
    if (ctx->period_ms == 0) {
        mydriver_blink_stop(ctx);
        return;
    }

    if (ctx->thread)
        return;

    ctx->thread = kthread_run(mydriver_blink_thread, ctx, "%s", ctx->name);
    if (IS_ERR(ctx->thread)) {
        pr_err("mydriver: cannot start kernel thread for %s", ctx->name);
        ctx->thread = NULL;
    }
}

static ssize_t led_green_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%s\n", led_green_state ? "on" : "off");
}

static ssize_t led_green_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_green_state = 1;
        mydriver_blink_stop(&green_ctx);
        mydriver_led_set(MYDRIVER_LED_GREEN, false);
    } else if (sysfs_streq(buf, "off")) {
        led_green_state = 0;
        mydriver_blink_stop(&green_ctx);
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
    } else {
        return -EINVAL;
    }

    return count;
}

static ssize_t led_red_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%s\n", led_red_state ? "on" : "off");
}

static ssize_t led_red_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_red_state = 1;
        mydriver_blink_stop(&red_ctx);
        mydriver_led_set(MYDRIVER_LED_RED, false);
    } else if (sysfs_streq(buf, "off")) {
        led_red_state = 0;
        mydriver_blink_stop(&red_ctx);
        mydriver_led_set(MYDRIVER_LED_RED, true);
    } else {
        return -EINVAL;
    }

    return count;
}

static ssize_t blink_period_green_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", green_ctx.period_ms);
}

static ssize_t blink_period_green_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    unsigned int value;
    int ret;

    ret = kstrtouint(buf, 0, &value);
    if (ret)
        return ret;

    green_ctx.period_ms = value;
    if (value > 0)
        mydriver_blink_start(&green_ctx);
    else
        mydriver_blink_stop(&green_ctx);

    return count;
}

static ssize_t blink_period_red_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%u\n", red_ctx.period_ms);
}

static ssize_t blink_period_red_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    unsigned int value;
    int ret;

    ret = kstrtouint(buf, 0, &value);
    if (ret)
        return ret;

    red_ctx.period_ms = value;
    if (value > 0)
        mydriver_blink_start(&red_ctx);
    else
        mydriver_blink_stop(&red_ctx);

    return count;
}

static DEVICE_ATTR(led_green, 0664, led_green_show, led_green_store);
static DEVICE_ATTR(led_red, 0664, led_red_show, led_red_store);
static DEVICE_ATTR(blink_period_green, 0664, blink_period_green_show, blink_period_green_store);
static DEVICE_ATTR(blink_period_red, 0664, blink_period_red_show, blink_period_red_store);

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

    ret = device_create_file(mydriverDevice, &dev_attr_blink_period_green);
    if (ret) {
        pr_err("mydriver: cannot create blink_period_green sysfs entry");
        device_remove_file(mydriverDevice, &dev_attr_led_red);
        device_remove_file(mydriverDevice, &dev_attr_led_green);
        device_destroy(mydriverClass, MKDEV(0, 0));
        class_destroy(mydriverClass);
        return ret;
    }

    ret = device_create_file(mydriverDevice, &dev_attr_blink_period_red);
    if (ret) {
        pr_err("mydriver: cannot create blink_period_red sysfs entry");
        device_remove_file(mydriverDevice, &dev_attr_blink_period_green);
        device_remove_file(mydriverDevice, &dev_attr_led_red);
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

    green_ctx.gpio = MYDRIVER_LED_GREEN;
    green_ctx.period_ms = 1000;
    green_ctx.state = &led_green_state;
    green_ctx.thread = NULL;
    green_ctx.name = "mydriver-green-blink";

    red_ctx.gpio = MYDRIVER_LED_RED;
    red_ctx.period_ms = 1000;
    red_ctx.state = &led_red_state;
    red_ctx.thread = NULL;
    red_ctx.name = "mydriver-red-blink";

    led_green_state = 0;
    led_red_state = 0;
    mydriver_led_set(MYDRIVER_LED_GREEN, true);
    mydriver_led_set(MYDRIVER_LED_RED, true);

    mydriver_blink_start(&green_ctx);
    mydriver_blink_start(&red_ctx);

    pr_info("mydriver: init successful");
    return 0;
}

static void __exit mydriver_exit(void)
{
    mydriver_blink_stop(&green_ctx);
    mydriver_blink_stop(&red_ctx);

    if (gpio_is_valid(MYDRIVER_LED_GREEN)) {
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
        gpio_free(MYDRIVER_LED_GREEN);
    }

    if (gpio_is_valid(MYDRIVER_LED_RED)) {
        mydriver_led_set(MYDRIVER_LED_RED, true);
        gpio_free(MYDRIVER_LED_RED);
    }

    device_remove_file(mydriverDevice, &dev_attr_blink_period_red);
    device_remove_file(mydriverDevice, &dev_attr_blink_period_green);
    device_remove_file(mydriverDevice, &dev_attr_led_red);
    device_remove_file(mydriverDevice, &dev_attr_led_green);
    device_destroy(mydriverClass, MKDEV(0, 0));
    class_destroy(mydriverClass);

    pr_info("mydriver: exit driver");
}

module_init(mydriver_init);
module_exit(mydriver_exit);

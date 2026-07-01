#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/gpio.h>
#include <linux/string.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/sysfs.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("mydriver");

#define DEVICE_NAME "mydriver"
#define CLASS_NAME "mydriver"
#define IOCTL_MAGIC 'L'
#define IOCTL_LED_SET _IOW(IOCTL_MAGIC, 1, int)
#define IOCTL_LED_GET _IOR(IOCTL_MAGIC, 2, int)
#define IOCTL_MAX_NR 2
#define MYDRIVER_BUFFER_SIZE 128

static char *led_green = "off";
static char *led_red = "off";
module_param_named(led_green, led_green, charp, 0644);
MODULE_PARM_DESC(led_green, "Initial state for green LED: on or off");
module_param_named(led_red, led_red, charp, 0644);
MODULE_PARM_DESC(led_red, "Initial state for red LED: on or off");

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

enum mydriver_led_gpio {
    MYDRIVER_LED_GREEN = 14, // PA14
    MYDRIVER_LED_RED = 13,   // PA13
};

enum mydriver_led_select {
    LED_GREEN = 0,
    LED_RED = 1,
};

struct led_ioctl {
    int led_select;
    int state;
};

struct mydriver_blink_ctx {
    unsigned int gpio;
    unsigned int period_ms;
    int *state;
    struct task_struct *thread;
    const char *name;
};

static dev_t dev_number;
static struct cdev mycdev;
static struct class *mydriverClass;
static struct device *mydriverDevice;
static char *kernel_buffer;

static bool led_requested_green;
static bool led_requested_red;
static int led_green_state;
static int led_red_state;
static struct mydriver_blink_ctx green_ctx;
static struct mydriver_blink_ctx red_ctx;

static void mydriver_led_set(unsigned int gpio, bool on)
{
    if (!gpio_is_valid(gpio))
        return;

    // Low-active LEDs: 0 = on, 1 = off
    gpio_set_value(gpio, on ? 0 : 1);
}

//Error codes:

//#define	EPERM		 1	/* Operation not permitted */
//#define	ENOENT		 2	/* No such file or directory */
//#define	ESRCH		 3	/* No such process */
//#define	EINTR		 4	/* Interrupted system call */
//#define	EIO		 5	/* I/O error */
//#define	ENXIO		 6	/* No such device or address */
//#define	E2BIG		 7	/* Argument list too long */
//#define	ENOEXEC		 8	/* Exec format error */
//#define	EBADF		 9	/* Bad file number */
//#define	ECHILD		10	/* No child processes */
//#define	EAGAIN		11	/* Try again */
//#define	ENOMEM		12	/* Out of memory */
//#define	EACCES		13	/* Permission denied */
//#define	EFAULT		14	/* Bad address */
//#define	ENOTBLK		15	/* Block device required */
//#define	EBUSY		16	/* Device or resource busy */
//#define	EEXIST		17	/* File exists */
//#define	EXDEV		18	/* Cross-device link */
//#define	ENODEV		19	/* No such device */
//#define	ENOTDIR		20	/* Not a directory */
//#define	EISDIR		21	/* Is a directory */
//#define	EINVAL		22	/* Invalid argument */
//#define	ENFILE		23	/* File table overflow */
//#define	EMFILE		24	/* Too many open files */
//#define	ENOTTY		25	/* Not a typewriter */
//#define	ETXTBSY		26	/* Text file busy */
//#define	EFBIG		27	/* File too large */
//#define	ENOSPC		28	/* No space left on device */
//#define	ESPIPE		29	/* Illegal seek */
//#define	EROFS		30	/* Read-only file system */
//#define	EMLINK		31	/* Too many links */
//#define	EPIPE		32	/* Broken pipe */
//#define	EDOM		33	/* Math argument out of domain of func */
//#define	ERANGE		34	/* Math result not representable */


static int mydriver_led_request(unsigned int gpio, const char *name)
{
    int ret;

    if (!gpio_is_valid(gpio))
        return -EINVAL;

    ret = gpio_request(gpio, name);
    if (ret) {
        pr_err("mydriver: cannot request GPIO %u for %s: %d\n", gpio, name, ret);
        return ret;
    }

    ret = gpio_direction_output(gpio, 1);
    if (ret) {
        pr_err("mydriver: cannot set GPIO %u as output: %d\n", gpio, ret);
        gpio_free(gpio);
        return ret;
    }

    return 0;
}

static void mydriver_set_led_state(int led, int state)
{
    unsigned int gpio = (led == LED_RED) ? MYDRIVER_LED_RED : MYDRIVER_LED_GREEN;

    if (led == LED_GREEN) {
        led_green_state = state ? 1 : 0;
        mydriver_led_set(gpio, state ? true : false);
    } else if (led == LED_RED) {
        led_red_state = state ? 1 : 0;
        mydriver_led_set(gpio, state ? true : false);
    }
}

static int mydriver_get_led_state(int led)
{
    if (led == LED_GREEN)
        return led_green_state;
    if (led == LED_RED)
        return led_red_state;
    return -EINVAL;
}

static ssize_t mydriver_read(struct file *file, char __user *userbuf,
                             size_t len, loff_t *offset)
{
    size_t msg_len;
    size_t bytes_available;
    size_t bytes_to_read;

    if (!kernel_buffer)
        return -EFAULT;

    msg_len = strlen(kernel_buffer);
    if (*offset >= msg_len)
        return 0;

    bytes_available = msg_len - *offset;
    bytes_to_read = min(len, bytes_available);

    if (copy_to_user(userbuf, kernel_buffer + *offset, bytes_to_read))
        return -EFAULT;

    *offset += bytes_to_read;
    return bytes_to_read;
}

static ssize_t mydriver_write(struct file *file, const char __user *userbuf,
                              size_t len, loff_t *offset)
{
    size_t to_copy = min(len, (size_t)MYDRIVER_BUFFER_SIZE - 1);

    if (!kernel_buffer)
        return -EFAULT;

    if (copy_from_user(kernel_buffer, userbuf, to_copy))
        return -EFAULT;

    kernel_buffer[to_copy] = '\0';
    pr_info("mydriver: write received %zu bytes\n", to_copy);

    return to_copy;
}

static int mydriver_open(struct inode *inode, struct file *file)
{
    pr_info("mydriver: device opened\n");
    return 0;
}

static int mydriver_release(struct inode *inode, struct file *file)
{
    pr_info("mydriver: device released\n");
    return 0;
}

static int mydriver_blink_thread(void *data)
{
    struct mydriver_blink_ctx *ctx = data;
    unsigned int half_period;

    while (!kthread_should_stop()) {
        half_period = ctx->period_ms / 2;
        if (!half_period)
            half_period = 1;

        mydriver_led_set(ctx->gpio, true);
        if (ctx->state)
            *(ctx->state) = 1;

        if (kthread_should_stop())
            break;
        msleep(half_period);

        if (kthread_should_stop())
            break;
        mydriver_led_set(ctx->gpio, false);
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
    if (!ctx)
        return;

    if (ctx->period_ms == 0) {
        if (ctx->thread)
            kthread_stop(ctx->thread);
        ctx->thread = NULL;
        return;
    }

    if (ctx->thread)
        return;

    ctx->thread = kthread_run(mydriver_blink_thread, ctx, "%s", ctx->name);
    if (IS_ERR(ctx->thread)) {
        pr_err("mydriver: cannot start kernel thread for %s\n", ctx->name);
        ctx->thread = NULL;
    }
}

static void mydriver_blink_stop(struct mydriver_blink_ctx *ctx)
{
    if (!ctx || !ctx->thread)
        return;

    kthread_stop(ctx->thread);
    ctx->thread = NULL;
}

static ssize_t led_green_show(struct device *dev, struct device_attribute *attr,
                              char *buf)
{
    return sprintf(buf, "%s\n", led_green_state ? "on" : "off");
}

static ssize_t led_green_store(struct device *dev, struct device_attribute *attr,
                               const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_green_state = 1;
        mydriver_blink_stop(&green_ctx);
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
    } else if (sysfs_streq(buf, "off")) {
        led_green_state = 0;
        mydriver_blink_stop(&green_ctx);
        mydriver_led_set(MYDRIVER_LED_GREEN, false);
    } else {
        return -EINVAL;
    }

    return count;
}

static ssize_t led_red_show(struct device *dev, struct device_attribute *attr,
                            char *buf)
{
    return sprintf(buf, "%s\n", led_red_state ? "on" : "off");
}

static ssize_t led_red_store(struct device *dev, struct device_attribute *attr,
                             const char *buf, size_t count)
{
    if (sysfs_streq(buf, "on")) {
        led_red_state = 1;
        mydriver_blink_stop(&red_ctx);
        mydriver_led_set(MYDRIVER_LED_RED, true);
    } else if (sysfs_streq(buf, "off")) {
        led_red_state = 0;
        mydriver_blink_stop(&red_ctx);
        mydriver_led_set(MYDRIVER_LED_RED, false);
    } else {
        return -EINVAL;
    }

    return count;
}

static ssize_t blink_period_green_show(struct device *dev,
                                       struct device_attribute *attr,
                                       char *buf)
{
    return sprintf(buf, "%u\n", green_ctx.period_ms);
}

static ssize_t blink_period_green_store(struct device *dev,
                                        struct device_attribute *attr,
                                        const char *buf, size_t count)
{
    unsigned int period;
    int ret;

    ret = kstrtouint(buf, 0, &period);
    if (ret)
        return ret;

    green_ctx.period_ms = period;
    if (period > 0)
        mydriver_blink_start(&green_ctx);
    else
        mydriver_blink_stop(&green_ctx);

    return count;
}

static ssize_t blink_period_red_show(struct device *dev,
                                     struct device_attribute *attr,
                                     char *buf)
{
    return sprintf(buf, "%u\n", red_ctx.period_ms);
}

static ssize_t blink_period_red_store(struct device *dev,
                                      struct device_attribute *attr,
                                      const char *buf, size_t count)
{
    unsigned int period;
    int ret;

    ret = kstrtouint(buf, 0, &period);
    if (ret)
        return ret;

    red_ctx.period_ms = period;
    if (period > 0)
        mydriver_blink_start(&red_ctx);
    else
        mydriver_blink_stop(&red_ctx);

    return count;
}

static DEVICE_ATTR(led_green, 0664, led_green_show, led_green_store);
static DEVICE_ATTR(led_red, 0664, led_red_show, led_red_store);
static DEVICE_ATTR(blink_period_green, 0664, blink_period_green_show,
                   blink_period_green_store);
static DEVICE_ATTR(blink_period_red, 0664, blink_period_red_show,
                   blink_period_red_store);

static long mydriver_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct led_ioctl payload;
    int ret = 0;

    if (_IOC_TYPE(cmd) != IOCTL_MAGIC)
        return -EINVAL;

    if (_IOC_NR(cmd) > IOCTL_MAX_NR)
        return -EINVAL;

    switch (cmd) {
    case IOCTL_LED_SET:
        if (copy_from_user(&payload, (void __user *)arg, sizeof(payload)))
            return -EFAULT;

        if (payload.led_select != LED_GREEN && payload.led_select != LED_RED)
            return -EINVAL;

        payload.state = payload.state ? 1 : 0;
        mydriver_set_led_state(payload.led_select, payload.state);
        pr_info("mydriver: IOCTL_LED_SET led=%d state=%d\n",
                payload.led_select, payload.state);
        break;

    case IOCTL_LED_GET:
        if (copy_from_user(&payload, (void __user *)arg, sizeof(payload)))
            return -EFAULT;

        if (payload.led_select != LED_GREEN && payload.led_select != LED_RED)
            return -EINVAL;

        payload.state = mydriver_get_led_state(payload.led_select);
        if (copy_to_user((void __user *)arg, &payload, sizeof(payload)))
            return -EFAULT;

        pr_info("mydriver: IOCTL_LED_GET led=%d state=%d\n",
                payload.led_select, payload.state);
        break;

    default:
        ret = -EINVAL;
        break;
    }

    return ret;
}

static const struct file_operations fops = {
    .owner = THIS_MODULE,
    .read = mydriver_read,
    .write = mydriver_write,
    .open = mydriver_open,
    .release = mydriver_release,
    .unlocked_ioctl = mydriver_ioctl,
};

static int __init mydriver_init(void)
{
    int ret;

    pr_info("mydriver: init\n");

    ret = alloc_chrdev_region(&dev_number, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        pr_err("mydriver: failed to allocate chrdev region: %d\n", ret);
        return ret;
    }

    cdev_init(&mycdev, &fops);
    mycdev.owner = THIS_MODULE;

    ret = cdev_add(&mycdev, dev_number, 1);
    if (ret) {
        pr_err("mydriver: cdev_add failed: %d\n", ret);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    mydriverClass = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(mydriverClass)) {
        pr_err("mydriver: class_create failed\n");
        ret = PTR_ERR(mydriverClass);
        cdev_del(&mycdev);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    mydriverDevice = device_create(mydriverClass, NULL, dev_number, NULL, DEVICE_NAME);
    if (IS_ERR(mydriverDevice)) {
        pr_err("mydriver: device_create failed\n");
        ret = PTR_ERR(mydriverDevice);
        class_destroy(mydriverClass);
        cdev_del(&mycdev);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    ret = device_create_file(mydriverDevice, &dev_attr_led_green);
    if (ret)
        goto err_remove_device;

    ret = device_create_file(mydriverDevice, &dev_attr_led_red);
    if (ret)
        goto err_remove_led_green;

    ret = device_create_file(mydriverDevice, &dev_attr_blink_period_green);
    if (ret)
        goto err_remove_led_red;

    ret = device_create_file(mydriverDevice, &dev_attr_blink_period_red);
    if (ret)
        goto err_remove_blink_period_green;

    ret = mydriver_led_request(MYDRIVER_LED_GREEN, "mydriver-green-led");
    if (ret) {
        pr_warn("mydriver: green LED GPIO not available\n");
    } else {
        led_requested_green = true;
    }

    ret = mydriver_led_request(MYDRIVER_LED_RED, "mydriver-red-led");
    if (ret) {
        pr_warn("mydriver: red LED GPIO not available\n");
    } else {
        led_requested_red = true;
    }

    led_green_state = sysfs_streq(led_green, "on") ? 1 : 0;
    led_red_state = sysfs_streq(led_red, "on") ? 1 : 0;
    mydriver_led_set(MYDRIVER_LED_GREEN, led_green_state);
    mydriver_led_set(MYDRIVER_LED_RED, led_red_state);
    pr_info("mydriver: initial led_green=%s led_red=%s\n", led_green,
            led_red);

    kernel_buffer = kmalloc(MYDRIVER_BUFFER_SIZE, GFP_KERNEL);
    if (!kernel_buffer) {
        pr_err("mydriver: kmalloc failed\n");
        ret = -ENOMEM;
        goto err_remove_blink_period_red;
    }

    strlcpy(kernel_buffer,
            "This is a sample mydriver buffer with more than one hundred characters. "
            "Use cat and echo to read and write data through the character device.",
            MYDRIVER_BUFFER_SIZE);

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

    mydriver_blink_start(&green_ctx);
    mydriver_blink_start(&red_ctx);

    pr_info("mydriver: init successful\n");
    return 0;

err_remove_blink_period_red:
    device_remove_file(mydriverDevice, &dev_attr_blink_period_green);
err_remove_blink_period_green:
    device_remove_file(mydriverDevice, &dev_attr_led_red);
err_remove_led_red:
    device_remove_file(mydriverDevice, &dev_attr_led_green);
err_remove_led_green:
    device_destroy(mydriverClass, dev_number);
    class_destroy(mydriverClass);
err_remove_device:
    cdev_del(&mycdev);
    unregister_chrdev_region(dev_number, 1);
    return ret;
}

static void __exit mydriver_exit(void)
{
    pr_info("mydriver: exit\n");

    mydriver_blink_stop(&green_ctx);
    mydriver_blink_stop(&red_ctx);

    if (led_requested_green) {
        mydriver_led_set(MYDRIVER_LED_GREEN, false);
        gpio_free(MYDRIVER_LED_GREEN);
    }
    if (led_requested_red) {
        mydriver_led_set(MYDRIVER_LED_RED, false);
        gpio_free(MYDRIVER_LED_RED);
    }

    device_remove_file(mydriverDevice, &dev_attr_blink_period_red);
    device_remove_file(mydriverDevice, &dev_attr_blink_period_green);
    device_remove_file(mydriverDevice, &dev_attr_led_red);
    device_remove_file(mydriverDevice, &dev_attr_led_green);
    device_destroy(mydriverClass, dev_number);
    class_destroy(mydriverClass);
    cdev_del(&mycdev);
    unregister_chrdev_region(dev_number, 1);

    kfree(kernel_buffer);
}

module_init(mydriver_init);
module_exit(mydriver_exit);

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/string.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver");

#define DEVICE_NAME "mydriver"
#define CLASS_NAME "mydriver"
#define IOCTL_MAGIC 'L'

// IOCTL commands
#define IOCTL_LED_SET _IOW(IOCTL_MAGIC, 1, int)  // Set on/off
#define IOCTL_LED_GET _IOR(IOCTL_MAGIC, 2, int)  // Get status

#define IOCTL_MAX_NR 2

static struct class *mydriverClass = NULL;
static struct device *mydriverDevice = NULL;
static dev_t dev_number;
static struct cdev mycdev;

static int led_green_state;
static int led_red_state;

enum mydriver_led_gpio {
    MYDRIVER_LED_GREEN = 14, //Pin PA14
    MYDRIVER_LED_RED = 13,
};

enum mydriver_led_select {
    LED_GREEN = 0,
    LED_RED = 1,
};

// IOCTL command structure
struct led_ioctl {
    int led_select; // 0 = Green,1 = Red
    int state;      // 0 = off, 1 = on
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
        pr_err("mydriver: cannot request GPIO %u for %s: %d\n",
            gpio, name, ret);
        return ret;
    }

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

// sysfs show/store functions
static ssize_t led_green_show(struct device *dev, struct device_attribute *attr,
                              char *buf)
{
    return sprintf(buf, "%d\n", led_green_state);
}

static ssize_t led_green_store(struct device *dev, struct device_attribute *attr,
                               const char *buf, size_t count)
{
    if (strncmp(buf, "off", 3) == 0) {
        mydriver_led_set(MYDRIVER_LED_GREEN, false); // low active
        led_green_state = 0;
    } else if (strncmp(buf, "on", 2) == 0) {
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
        led_green_state = 1;
    }
    return count;
}

// sysfs show/store functions for led_red
static ssize_t led_red_show(struct device *dev, struct device_attribute *attr,
                            char *buf)
{
    return sprintf(buf, "%d\n", led_red_state);
}

static ssize_t led_red_store(struct device *dev, struct device_attribute *attr,
                             const char *buf, size_t count)
{
    if (strncmp(buf, "off", 3) == 0) {
        mydriver_led_set(MYDRIVER_LED_RED, false); // low active
        led_red_state = 0;
    } else if (strncmp(buf, "on", 2) == 0) {
        mydriver_led_set(MYDRIVER_LED_RED, true);
        led_red_state = 1;
    }
    return count;
}

static DEVICE_ATTR(led_green, 0664, led_green_show, led_green_store);
static DEVICE_ATTR(led_red, 0664, led_red_show, led_red_store);

// IOCTL handler
static long mydriver_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct led_ioctl payload;
    int ret = 0;

    // Validate command
    if (_IOC_TYPE(cmd) != IOCTL_MAGIC) {
        pr_err("mydriver: invalid ioctl magic\n");
        return -EINVAL;
    }

    if (_IOC_NR(cmd) > IOCTL_MAX_NR) {
        pr_err("mydriver: invalid ioctl number\n");
        return -EINVAL;
    }

    switch (cmd) {
        case IOCTL_LED_SET:
            if (copy_from_user(&payload, (struct led_ioctl *)arg,
                             sizeof(struct led_ioctl))) {
                pr_err("mydriver: failed to copy from user\n");
                return -EFAULT;
            }

            pr_info("mydriver: IOCTL_LED_SET - LED %d, state %d\n",
                    payload.led_select, payload.state);

            if (payload.led_select == LED_GREEN) {
                mydriver_led_set(MYDRIVER_LED_GREEN, payload.state ? false : true);
                led_green_state = payload.state;
            } else if (payload.led_select == LED_RED) {
                mydriver_led_set(MYDRIVER_LED_RED, payload.state ? false : true);
                led_red_state = payload.state;
            } else {
                return -EINVAL;
            }
            break;

        case IOCTL_LED_GET:
            if (copy_from_user(&payload, (struct led_ioctl *)arg,
                             sizeof(struct led_ioctl))) {
                pr_err("mydriver: failed to copy from user\n");
                return -EFAULT;
            }

            if (payload.led_select == LED_GREEN) {
                payload.state = led_green_state;
            } else if (payload.led_select == LED_RED) {
                payload.state = led_red_state;
            } else {
                return -EINVAL;
            }

            pr_info("mydriver: IOCTL_LED_GET - LED %d, state %d\n",
                    payload.led_select, payload.state);

            if (copy_to_user((struct led_ioctl *)arg, &payload,
                           sizeof(struct led_ioctl))) {
                pr_err("mydriver: failed to copy to user\n");
                return -EFAULT;
            }
            break;

        default:
            return -ENOTTY;
    }

    return ret;
}


static struct file_operations fops = {
    .owner = THIS_MODULE,
    .unlocked_ioctl = mydriver_ioctl,
};

static int __init mydriver_init(void)
{
    int ret = 0;

    pr_info("mydriver: init\n");

    // Allocate character device 
    ret = alloc_chrdev_region(&dev_number, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        pr_err("mydriver: failed to allocate chrdev region\n");
        return ret;
    }


    mydriverClass = class_create(THIS_MODULE, CLASS_NAME);
    if (IS_ERR(mydriverClass)) {
        pr_err("mydriver: failed to create class\n");
        unregister_chrdev_region(dev_number, 1);
        return PTR_ERR(mydriverClass);
    }


    mydriverDevice = device_create(mydriverClass, NULL, dev_number, NULL,
                                   DEVICE_NAME);
    if (IS_ERR(mydriverDevice)) {
        pr_err("mydriver: failed to create device\n");
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return PTR_ERR(mydriverDevice);
    }


    cdev_init(&mycdev, &fops);
    mycdev.owner = THIS_MODULE;
    ret = cdev_add(&mycdev, dev_number, 1);
    if (ret) {
        pr_err("mydriver: failed to add cdev\n");
        device_destroy(mydriverClass, dev_number);
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    // Create sysfs attributes
    ret = device_create_file(mydriverDevice, &dev_attr_led_green);
    if (ret < 0) {
        pr_err("mydriver: failed to create led_green attribute\n");
        cdev_del(&mycdev);
        device_destroy(mydriverClass, dev_number);
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    ret = device_create_file(mydriverDevice, &dev_attr_led_red);
    if (ret < 0) {
        pr_err("mydriver: failed to create led_red attribute\n");
        device_remove_file(mydriverDevice, &dev_attr_led_green);
        cdev_del(&mycdev);
        device_destroy(mydriverClass, dev_number);
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    // Request GPIO pins
    ret = mydriver_led_request(MYDRIVER_LED_GREEN, "mydriver-green-led");
    if (ret < 0) {
        pr_err("mydriver: failed to request green LED GPIO\n");
        device_remove_file(mydriverDevice, &dev_attr_led_red);
        device_remove_file(mydriverDevice, &dev_attr_led_green);
        cdev_del(&mycdev);
        device_destroy(mydriverClass, dev_number);
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    ret = mydriver_led_request(MYDRIVER_LED_RED, "mydriver-red-led");
    if (ret < 0) {
        pr_err("mydriver: failed to request red LED GPIO\n");
        gpio_free(MYDRIVER_LED_GREEN);
        device_remove_file(mydriverDevice, &dev_attr_led_red);
        device_remove_file(mydriverDevice, &dev_attr_led_green);
        cdev_del(&mycdev);
        device_destroy(mydriverClass, dev_number);
        class_destroy(mydriverClass);
        unregister_chrdev_region(dev_number, 1);
        return ret;
    }

    // Initialize LEDs to off (low active = high value)
    mydriver_led_set(MYDRIVER_LED_GREEN, true);
    mydriver_led_set(MYDRIVER_LED_RED, true);
    led_green_state = 0;
    led_red_state = 0;

    pr_info("mydriver: successfully initialized with major number %d\n",
            MAJOR(dev_number));

    return 0;
}

static void __exit mydriver_exit(void)
{
    pr_info("mydriver: exit\n");

    // Turn off LEDs ! Low Active
    if (gpio_is_valid(MYDRIVER_LED_GREEN)) {
        mydriver_led_set(MYDRIVER_LED_GREEN, true);
        gpio_free(MYDRIVER_LED_GREEN);
    }

    if (gpio_is_valid(MYDRIVER_LED_RED)) {
        mydriver_led_set(MYDRIVER_LED_RED, true);
        gpio_free(MYDRIVER_LED_RED);
    }

    // Remove sysfs attributes
    device_remove_file(mydriverDevice, &dev_attr_led_green);
    device_remove_file(mydriverDevice, &dev_attr_led_red);

    // Destroy character device
    cdev_del(&mycdev);

    // Destroy device and class
    device_destroy(mydriverClass, dev_number);
    class_destroy(mydriverClass);

    // Unregister character device region
    unregister_chrdev_region(dev_number, 1);

    pr_info("mydriver: cleanup complete\n");
}

module_init(mydriver_init);
module_exit(mydriver_exit);

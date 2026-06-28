#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/slab.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver with GPIO LED control");


#define DEVICE_NAME "mydriver"
#define CLASS_NAME "chrdev"
static int major = 0;

static struct class* mydriverClass = NULL;
static struct device* mydriverDevice = NULL;

static char* kernel_buffer = NULL;


static ssize_t mydriver_read (struct file* file, char __user* userbuf, size_t len, loff_t* offset)
{
	unsigned int msg_len = strlen(kernel_buffer);
	unsigned int bytes_available_for_read = msg_len - *offset;
	unsigned int bytes_to_read = min(len, bytes_available_for_read);

	if (*offset >= msg_len) {
		return 0;
	}

	if(copy_to_user(userbuf, kernel_buffer + *offset, bytes_to_read) != 0) {
		return -EFAULT;
	}

	*offset += bytes_to_read;


	return bytes_to_read;
}

static ssize_t mydriver_write (struct file* file, const char __user* userbuf, size_t len, loff_t* offset)
{
	// -1 because need to reserve space for the null terminator
	if(len > 98) {
		return -EINVAL;
	}

	if(copy_from_user(kernel_buffer, userbuf, len) != 0) {
		return -EFAULT;
	}

	kernel_buffer[len] = '\0';

	pr_info("mydriver: received: %s\n", kernel_buffer);

	return len;
}

static int mydriver_open (struct inode* node, struct file* file)
{
	pr_info("mydriver: opened\n");

    return 0;

}


static int mydriver_release (struct inode* node, struct file* file)
{
	pr_info("mydriver: released\n");

    return 0;
}








static struct file_operations fops = 
{
	.read = mydriver_read,
	.write = mydriver_write,
	.open = mydriver_open,
	.release = mydriver_release
};





static int __init mydriver_init(void)
{
	pr_info("mydriver: Init Function startet");

	major = register_chrdev(0, DEVICE_NAME, &fops);
	if (major < 0) {
		printk(KERN_ALERT "Registering sd failed with %d\n", major);
		pr_info("mydriver: Registering sd failed with %d\n", major);
		return major;
	}

	mydriverClass = class_create(THIS_MODULE, CLASS_NAME);
	if (IS_ERR(mydriverClass))
	{
		pr_info("mydriver: class create failed\n");
		unregister_chrdev(major, DEVICE_NAME);
		return -PTR_ERR(mydriverClass);
	}

	mydriverDevice = device_create(mydriverClass, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);

	if (IS_ERR(mydriverDevice)) 
	{
		pr_info("mydriver: device create failed\n");
		class_destroy(mydriverClass);
    	unregister_chrdev(major, DEVICE_NAME);
		return -PTR_ERR(mydriverDevice);
	}

	kernel_buffer = kmalloc(100, GFP_KERNEL);
	if (!kernel_buffer) {
		class_destroy(mydriverClass);
		unregister_chrdev(major, DEVICE_NAME);
		pr_info("kmalloc failed");
		return -ENOMEM;
	}
	strcpy(kernel_buffer, "My very long string that is very very long.\0");

	pr_info("mydriver: init successful\n");

	return 0;
}

static void __exit mydriver_exit(void){
	kfree(kernel_buffer);
	device_destroy(mydriverClass, MKDEV(major, 0));
	class_destroy(mydriverClass);
	unregister_chrdev(major, DEVICE_NAME);
}


module_init(mydriver_init);
module_exit(mydriver_exit);


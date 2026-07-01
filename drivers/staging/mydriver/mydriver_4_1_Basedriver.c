#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SchneSchaPfa");
MODULE_DESCRIPTION("myDriver");

static int __init mydriver_init(void)
{
  pr_info("mydriver: init\n");
  return 0;
}

static void __exit mydriver_exit(void)
{
  pr_info("mydriver: exit\n");
}

module_init(mydriver_init);
module_exit(mydriver_exit);

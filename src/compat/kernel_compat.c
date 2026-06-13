#include "kernel_compat.h"
#include <linux/printk.h>
#include <linux/errno.h>

// 全局变量定义
uint32_t kp_kernel_version = 0;

struct file *(*kf_filp_open)(const char *filename, int flags, uint16_t mode) = NULL;
ssize_t (*kf_kernel_write)(struct file *file, const void *buf, size_t count, long long *pos) = NULL;
int (*kf_vfs_fsync)(struct file *file, int datasync) = NULL;
int (*kf_filp_close)(struct file *filp, void *id) = NULL;

void (*kf_kmsg_dump_rewind)(void *iter_or_dumper) = NULL;
bool (*kf_kmsg_dump_get_buffer)(void *iter_or_dumper, bool syslog, char *buf, size_t size, size_t *len) = NULL;

long compat_init(void)
{
    // 直接使用 KernelPatch 框架提供的 kver 变量
    kp_kernel_version = kver;
    pr_info("[kpm_alt_pstore] 检测到内核版本: %d.%d.%d (0x%08x)\n",
            KERNEL_VERSION_MAJOR(kp_kernel_version),
            KERNEL_VERSION_MINOR(kp_kernel_version),
            KERNEL_VERSION_PATCH(kp_kernel_version),
            kp_kernel_version);

    // 动态获取 VFS 相关的符号地址
    kfunc_lookup_name(filp_open);
    kfunc_lookup_name(kernel_write);
    kfunc_lookup_name(vfs_fsync);
    kfunc_lookup_name(filp_close);

    // 动态获取 kmsg 相关的符号地址
    kfunc_lookup_name(kmsg_dump_rewind);
    kfunc_lookup_name(kmsg_dump_get_buffer);

    // 验证所有必需的内核符号是否成功找到
    if (!kf_filp_open || !kf_kernel_write || !kf_vfs_fsync || !kf_filp_close ||
        !kf_kmsg_dump_rewind || !kf_kmsg_dump_get_buffer) {
        pr_err("[kpm_alt_pstore] 动态查找核心内核符号失败！\n");
        return -ENOENT;
    }

    pr_info("[kpm_alt_pstore] 内核兼容层初始化完成\n");
    return 0;
}

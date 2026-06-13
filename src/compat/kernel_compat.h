#ifndef __KERNEL_COMPAT_H__
#define __KERNEL_COMPAT_H__

#include <compiler.h>
#include <kpmodule.h>
#include <ksyms.h>
#include <stdbool.h>
#include <common.h>

#undef kfunc_lookup_name
#define kfunc_lookup_name(func) \
    kf_##func = (typeof(kf_##func))kallsyms_lookup_name(#func ".cfi_jt"); \
    if (!kf_##func) kf_##func = (typeof(kf_##func))kallsyms_lookup_name(#func)

struct file;

#define O_WRONLY 00000001
#define O_CREAT  00000100
#define O_TRUNC  00001000

// 声明 VFS 内核函数指针
extern struct file *(*kf_filp_open)(const char *filename, int flags, uint16_t mode);
extern ssize_t (*kf_kernel_write)(struct file *file, const void *buf, size_t count, long long *pos);
extern int (*kf_vfs_fsync)(struct file *file, int datasync);
extern int (*kf_filp_close)(struct file *filp, void *id);

// 声明 kmsg 相关的函数指针
extern void (*kf_kmsg_dump_rewind)(void *iter_or_dumper);
extern bool (*kf_kmsg_dump_get_buffer)(void *iter_or_dumper, bool syslog, char *buf, size_t size, size_t *len);

// 运行时内核版本
extern uint32_t kp_kernel_version;

#ifndef KERNEL_VERSION_CODE
#define KERNEL_VERSION_CODE(major, minor, patch) (((major) << 16) + ((minor) << 8) + (patch))
#endif
#ifndef KERNEL_VERSION_MAJOR
#define KERNEL_VERSION_MAJOR(version) (((version) >> 16) & 0xFF)
#endif
#ifndef KERNEL_VERSION_MINOR
#define KERNEL_VERSION_MINOR(version) (((version) >> 8) & 0xFF)
#endif
#ifndef KERNEL_VERSION_PATCH
#define KERNEL_VERSION_PATCH(version) ((version) & 0xFF)
#endif

// 兼容层初始化
long compat_init(void);

#endif // __KERNEL_COMPAT_H__

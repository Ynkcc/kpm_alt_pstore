#include "kernel_compat.h"
#include <compiler.h>
#include <kpmodule.h>
#include <hook.h>
#include <linux/errno.h>
#include <linux/printk.h>
#include <linux/string.h>

#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline bool IS_ERR(const void *ptr) {
    return IS_ERR_VALUE(ptr);
}
static inline long PTR_ERR(const void *ptr) {
    return (long)ptr;
}

// 模块元数据声明
KPM_NAME("kpm_alt_pstore");
KPM_VERSION("1.0.0");
KPM_LICENSE("GPL v2");
KPM_AUTHOR("ynk");
KPM_DESCRIPTION("Alternative pstore via panic-time log dumper");

#define LOG_BUF_SIZE (256 * 1024)  // 256KB 静态缓冲区，防止 panic 路径动态分配内存死锁
#define DUMP_PATH "/data/kmsg_panic.txt"

static char log_buf[LOG_BUF_SIZE];
static int is_dumping = 0;

#define local_irq_enable()      asm volatile("msr daifclr, #2" : : : "memory")
#define local_irq_disable()     asm volatile("msr daifset, #2" : : : "memory")

// smp_send_stop before 拦截 Hook 回调
static void alt_pstore_smp_send_stop_hook(hook_fargs0_t *args, void *udata) {
    // 1. 防重入保护
    if (is_dumping) {
        return;
    }
    is_dumping = 1;

    pr_info("[kpm_alt_pstore] 检测到 smp_send_stop 被调用，启动 panic 日志转储机制...\n");

    // 2. 准备兼容的 kmsg dumper 迭代器上下文
    char dumper_ctx[128];
    memset(dumper_ctx, 0, sizeof(dumper_ctx));

    if (kp_kernel_version < KERNEL_VERSION_CODE(5, 10, 0)) {
        // 对于 4.14 / 4.19 / 5.4 等旧版内核，dumper->active 在偏移 32 字节处，必须设为 true
        *(bool *)(dumper_ctx + 32) = true;
    }

    // 重置 kmsg 获取位置
    kf_kmsg_dump_rewind(dumper_ctx);

    // 3. 读取完整的 kmsg 日志缓存
    size_t len = 0;
    bool ok = kf_kmsg_dump_get_buffer(dumper_ctx, true, log_buf, LOG_BUF_SIZE, &len);

    if (ok && len > 0) {
        struct file *file;
        long long pos = 0;

        pr_info("[kpm_alt_pstore] 成功提取到 %zu 字节的 panic 环形缓冲区日志，开始写入文件系统...\n", len);

        // 4. 临时恢复本地中断：
        // panic 函数在入口处会完全关闭中断，如果此时不开启中断，
        // 存储驱动（如 UFS/eMMC）在同步写盘和 fsync 时将无法收到完成中断，从而导致永久挂起（死锁）。
        local_irq_enable();

        // 5. 调用 VFS 写入日志文件
        file = kf_filp_open(DUMP_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (!IS_ERR(file)) {
            ssize_t written = kf_kernel_write(file, log_buf, len, &pos);
            int sync_ret = kf_vfs_fsync(file, 0);
            kf_filp_close(file, NULL);

            pr_info("[kpm_alt_pstore] 日志转储结果: 写入字节数=%ld, 同步结果=%d\n", (long)written, sync_ret);
            if (written > 0 && sync_ret == 0) {
                pr_info("[kpm_alt_pstore] Panic 日志成功落盘至 " DUMP_PATH "\n");
            } else {
                pr_err("[kpm_alt_pstore] Panic 日志落盘未完全成功或同步失败！\n");
            }
        } else {
            pr_err("[kpm_alt_pstore] 无法打开转储目标路径 " DUMP_PATH "，错误代码: %ld\n", PTR_ERR(file));
        }

        // 6. 还原中断状态，继续内核正常的 panic 执行链
        local_irq_disable();
    } else {
        pr_err("[kpm_alt_pstore] 获取 kmsg 缓冲区失败！\n");
    }
}

// 模块入口
static long alt_pstore_init(const char *args, const char *event, void *reserved) {
    pr_info("[kpm_alt_pstore] 初始化适配...\n");

    long ret = compat_init();
    if (ret != 0) {
        pr_err("[kpm_alt_pstore] 内核版本或符号适配加载失败: %ld\n", ret);
        return ret;
    }

    void *smp_send_stop_addr = (void *)kallsyms_lookup_name("smp_send_stop");
    if (!smp_send_stop_addr) {
        pr_err("[kpm_alt_pstore] 系统未导出或找不到 smp_send_stop 符号\n");
        return -ENOENT;
    }

    // Hook 拦截无参的 smp_send_stop 函数
    hook_err_t err = hook_wrap0(smp_send_stop_addr, alt_pstore_smp_send_stop_hook, NULL, NULL);
    if (err != HOOK_NO_ERR) {
        pr_err("[kpm_alt_pstore] 挂钩 smp_send_stop 失败: %d\n", err);
        return -EINVAL;
    }

    pr_info("[kpm_alt_pstore] 初始化成功，挂钩 smp_send_stop 成功！\n");
    return 0;
}

// 模块出口
static long alt_pstore_exit(void *reserved) {
    pr_info("[kpm_alt_pstore] 注销清理...\n");

    void *smp_send_stop_addr = (void *)kallsyms_lookup_name("smp_send_stop");
    if (smp_send_stop_addr) {
        hook_unwrap(smp_send_stop_addr, alt_pstore_smp_send_stop_hook, NULL);
    }

    pr_info("[kpm_alt_pstore] 模块已安全注销。\n");
    return 0;
}

KPM_INIT(alt_pstore_init);
KPM_EXIT(alt_pstore_exit);

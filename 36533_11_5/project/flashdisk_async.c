/**
 * @file flashdisk_async.c
 * @brief Flash文件系统异步初始化实现（项目层，不修改原厂SDK）
 *
 * 说明：
 * 1. 本文件在项目层（project目录），不修改原厂SDK
 * 2. 实现Flash文件系统的异步初始化，避免阻塞启动流程
 * 3. 启动时立即返回，Flash初始化在后台进行
 */

#include "flashdisk/flashdisk.h"
#include "osal/task.h"
#include "osal/sleep.h"
#include "osal/printf.h"

/**
 * @brief Flash初始化状态（项目层）
 */
static volatile int g_flash_async_inited = 0;
static volatile int g_flash_async_result = 0;

/**
 * @brief Flash初始化线程函数
 *
 * 在后台线程中调用原厂的同步初始化函数
 */
static void flash_init_thread(void *param)
{
    os_printf("[FlashAsync] 后台初始化线程启动...\n");

    // 调用原厂的同步初始化函数（在后台线程中执行）
    flash_fatfs_init();

    // 更新状态
    g_flash_async_inited = 1;
    g_flash_async_result = flash_fatfs_get_state();

    if(g_flash_async_result == FLASH_STATE_READY) {
        os_printf("[FlashAsync] Flash文件系统初始化成功！\n");
    } else {
        os_printf("[FlashAsync] Flash文件系统初始化失败，状态=%d\n", g_flash_async_result);
    }

    // 线程自动退出
}

/**
 * @brief Flash文件系统异步初始化（项目层实现）
 *
 * 启动一个后台线程来初始化Flash，不阻塞主启动流程
 */
void flash_fatfs_init_async(void)
{
    os_printf("[FlashAsync] 启动异步初始化...\n");

    // 重置状态
    g_flash_async_inited = 0;
    g_flash_async_result = 0;

    // 创建后台初始化线程
    // 参数说明：
    // - 优先级：OS_TASK_PRIORITY_LOW（低优先级，不影响启动）
    // - 栈大小：2048字节（足够初始化使用）
    if(os_task_create("flash_init",
                      flash_init_thread,
                      NULL,
                      OS_TASK_PRIORITY_LOW,
                      0,
                      NULL,
                      2048) == 0) {
        os_printf("[FlashAsync] 后台线程创建成功\n");
    } else {
        os_printf("[FlashAsync] 后台线程创建失败！\n");
    }
}

/**
 * @brief 等待Flash初始化完成（带超时）
 *
 * @param timeout_ms 超时时间（毫秒），0表示不等待
 * @return int 1-初始化完成，0-未完成
 */
int flash_fatfs_async_wait(int timeout_ms)
{
    int elapsed = 0;
    const int check_interval = 50;  // 每50ms检查一次

    if(timeout_ms == 0) {
        // 不等待，直接返回当前状态
        return g_flash_async_inited;
    }

    while(elapsed < timeout_ms) {
        if(g_flash_async_inited) {
            return 1;  // 初始化完成
        }

        os_sleep_ms(check_interval);
        elapsed += check_interval;
    }

    return 0;  // 超时
}

/**
 * @brief 获取异步初始化是否完成
 *
 * @return int 1-已完成，0-未完成
 */
int flash_fatfs_async_is_done(void)
{
    return g_flash_async_inited;
}

/**
 * @brief 获取异步初始化结果
 *
 * @return int FLASH_STATE_* 状态值
 */
int flash_fatfs_async_get_result(void)
{
    return g_flash_async_result;
}

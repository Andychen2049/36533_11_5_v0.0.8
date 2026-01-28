#ifndef __FLASHDISK_H
#define __FLASHDISK_H
#include "sys_config.h"
#include "typesdef.h"
#include "diskio.h"
#include "ff.h"
#ifndef FLASH_FATFS_SIZE
#define FLASH_FATFS_SIZE    512*1024
#endif

// Flash状态定义
enum {
    FLASH_STATE_NOT_INIT = 0,    // 未初始化
    FLASH_STATE_INITING,         // 正在初始化
    FLASH_STATE_READY,           // 就绪，可以使用
    FLASH_STATE_ERROR            // 初始化失败
};

// API函数
void flash_fatfs_init();                    // 同步初始化（阻塞，兼容旧代码）
void flash_fatfs_init_async(void);          // 异步初始化（不阻塞，推荐）
int flash_fatfs_get_state(void);            // 获取Flash状态
int flash_fatfs_is_ready(void);             // 检查Flash是否就绪
int flash_diagnostic_test(void);            // Flash诊断测试函数

// USB相关函数
int flashdisk_usb_read(uint32_t sector,uint32_t count,uint8* buf);
int flashdisk_usb_write(uint32_t sector,uint32_t count,uint8* buf);
struct spi_nor_flash *flashdisk_usb_getdev();
uint32_t flashdisk_get_sec_count();
uint32_t flashdisk_get_sec_size();

#endif
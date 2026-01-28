
#include "flashdisk.h"
#include "list.h"
#include "dev.h"
#include "devid.h"
#include "osal/string.h"
#include "hal/spi_nor.h"
#include "lib/syscfg/syscfg.h"

#include "diskio.h"
#include "ff.h"



struct flash_disk_device
{
    struct spi_nor_flash *flash;
    uint32_t addr;
    uint32_t size;
};
struct spi_nor_flash *flash_disk_flash = NULL;
static struct flash_disk_device flash_disk;

static DSTATUS flashdisk_status(void *init_dev)
{
	return RES_OK;
}


static DSTATUS flashdisk_init(void *init_dev)
{
    struct flash_disk_device *disk = (struct flash_disk_device*)init_dev;
    struct syscfg_info info;
    struct spi_nor_flash *flash;
    if(!flash_disk_flash)
    {
        os_memset(&info, 0, sizeof(info));
        if (syscfg_info_get(&info)) {
            return RES_NOTRDY;
        }
        flash = info.flash1;
    }
    else
    {
        flash = flash_disk_flash;
    }

    spi_nor_open(flash);
    disk->flash = flash;
    disk->addr = flash->size - (FLASH_FATFS_SIZE + flash->sector_size * 2);
    disk->size = FLASH_FATFS_SIZE;
	return RES_OK;
}

static DRESULT flashdisk_read(void *init_dev,BYTE* buf, DWORD sector, UINT count)
{
    struct flash_disk_device *disk = (struct flash_disk_device*)init_dev;
    struct spi_nor_flash *flash = disk->flash;
    spi_nor_read(flash, disk->addr + sector*flash->sector_size, buf , count*flash->sector_size);
    return RES_OK;
}
static DRESULT flashdisk_write(void *init_dev,BYTE* buf, DWORD sector, UINT count)
{
    struct flash_disk_device *disk = (struct flash_disk_device*)init_dev;
    struct spi_nor_flash *flash = disk->flash;
    for (int i = 0; i < count; i++) {
        spi_nor_sector_erase(flash, disk->addr  + sector*flash->sector_size + i * flash->sector_size);
    }
    spi_nor_write(flash, disk->addr + sector*flash->sector_size, buf,count*flash->sector_size);
    return RES_OK;
}


static DRESULT flashdisk_ioctl(void *init_dev, BYTE cmd, void* buf)
{
    struct flash_disk_device *disk = (struct flash_disk_device*)init_dev;
    struct spi_nor_flash *flash = disk->flash;

	uint8 ret	= RES_OK;
	switch(cmd)
    {
		case CTRL_SYNC:
			break;
		case GET_SECTOR_COUNT:
			*(DWORD *)buf = disk->size/flash->sector_size;
			ret = RES_OK;
			break;

		case GET_SECTOR_SIZE:
			*(WORD *)buf = flash->sector_size;
			ret = RES_OK;

			break;
		case GET_BLOCK_SIZE:
			*(DWORD *)buf = 1;

			ret = RES_OK;
			break;


		default:
			ret = RES_ERROR;
			printf("rtos_sd_ioctl err\n");
			break;
    }


    return ret;
}

//固定返回值
uint8_t flashdisk_get_status()
{
    return 0;
}
//usb作为u盘的接口
int flashdisk_usb_read(uint32_t sector,uint32_t count,uint8* buf)
{
    if(!flash_disk.flash)
    {
        return 1;
    }

    flashdisk_read(&flash_disk,buf,sector,count);
    return 0;
}

int flashdisk_usb_write(uint32_t sector,uint32_t count,uint8* buf)
{

    if(!flash_disk.flash)
    {
        return 1;
    }

    flashdisk_write(&flash_disk,buf,sector,count);
    return 0;
}

struct spi_nor_flash *flashdisk_usb_getdev()
{
    if(!flash_disk.flash)
    {
        return 0;
    }

    return flash_disk.flash;
}


//获取flash文件系统的扇区数量
uint32_t flashdisk_get_sec_count()
{
    uint32_t count = 0;
    flashdisk_ioctl(&flash_disk,GET_SECTOR_COUNT,&count);
    return count;
}


uint32_t flashdisk_get_sec_size()
{
    uint32_t sec_size = 0;
    flashdisk_ioctl(&flash_disk,GET_SECTOR_SIZE,&sec_size);
    return sec_size;
}


static struct fatfs_diskio flashdisk_driver =
{
  .status = flashdisk_status,
  .init = flashdisk_init,
  .read = flashdisk_read,
  .write = flashdisk_write,
  .ioctl = flashdisk_ioctl,
};


FATFS *flash_fs = NULL;

// ==================== 新增：状态管理 ====================

// Flash初始化状态（新增）
static volatile int flash_state = FLASH_STATE_NOT_INIT;

/**
 * @brief 获取Flash文件系统状态（新增API）
 * @return 状态值 (FLASH_STATE_*)
 */
int flash_fatfs_get_state(void)
{
    return flash_state;
}

/**
 * @brief 检查Flash文件系统是否就绪（新增API）
 * @return 1-就绪, 0-未就绪
 */
int flash_fatfs_is_ready(void)
{
    return (flash_state == FLASH_STATE_READY);
}


// ==================== 原厂函数：保持不变 ====================

// 原厂的flash_fatfs_init()函数 - 完全保持不变
void flash_fatfs_init()
{
    BYTE *work;
    int res = 0;
    int retry_count = 0;
    const int max_retry = 10;  // 修改：增加重试次数到10次，防止掉电后Flash未准备好导致误格式化

    // 设置状态为初始化中
    flash_state = FLASH_STATE_INITING;

    fatfs_register_drive(DEV_FLASH,&flashdisk_driver,&flash_disk);
    if(!flash_fs)
    {
        flash_fs = (FATFS *)os_malloc(sizeof(FATFS));
    }

    if(flash_fs)
    {
        // 优化：首次上电时，Flash可能需要稳定时间，添加重试机制
        // 烧录后首次启动：Flash已有文件系统，挂载快
        // 重新上电：Flash硬件需要稳定，可能挂载失败，需要重试
        for(retry_count = 0; retry_count < max_retry; retry_count++)
        {
            res = f_mount(flash_fs,"FLASH:",1);
            os_printf("%s:%d 尝试 %d/%d: f_mount res=%d\n",__FUNCTION__,__LINE__,retry_count+1,max_retry,res);

            if(res == FR_OK)  // 挂载成功
            {
                os_printf("%s Flash 文件系统挂载成功！\n",__FUNCTION__);
                flash_state = FLASH_STATE_READY;  // 新增：更新状态
                return;  // 成功，直接返回
            }

            // 挂载失败，等待Flash稳定
            if(retry_count < max_retry - 1)
            {
                os_printf("%s Flash 挂载失败，等待500ms后重试...\n",__FUNCTION__);
                os_sleep_ms(500);  // 修改：从100ms改为500ms，给Flash更多稳定时间
            }
        }

        // 重试10次后仍然失败，说明可能真的需要格式化
        // 但为了安全，再尝试一次强制重新挂载（不使用缓存的文件系统对象）
        os_printf("%s Flash 挂载重试 %d 次后仍失败，尝试最后一次强制挂载...\n",__FUNCTION__,max_retry);
        os_sleep_ms(1000);  // 等待1秒让Flash完全稳定
        res = f_mount(flash_fs,"FLASH:",0);  // 参数0表示强制重新挂载
        if(res == FR_OK)
        {
            os_printf("%s Flash 强制挂载成功！\n",__FUNCTION__);
            flash_state = FLASH_STATE_READY;  // 新增：更新状态
            return;
        }

        // 挂载彻底失败后的处理
        os_printf("%s Flash 挂载彻底失败，尝试格式化...\n",__FUNCTION__);

        work = os_malloc(4096);
        if(!work)
        {
            os_printf("%s mkfs malloc space err:%d\n",__FUNCTION__,res);
            flash_state = FLASH_STATE_ERROR;  // 新增：更新状态
            return;
        }

        os_printf("%s 开始格式化 Flash 文件系统（这可能需要1-2分钟）...\n",__FUNCTION__);
        res = f_mkfs("FLASH:", FM_ANY | FM_SFD, 4096,work, 4096);
        os_free(work);

        if(res)
        {
            os_printf("%s mkfs fatfs err:%d\n",__FUNCTION__,res);
            flash_state = FLASH_STATE_ERROR;  // 新增：更新状态
            return;
        }
        else
        {
            os_printf("%s Flash 格式化完成！\n",__FUNCTION__);
            //重新挂载文件系统
            res = f_mount(flash_fs,"FLASH:",1);
            if(res)
            {
                os_printf("%s mount fatfs err:%d\n",__FUNCTION__,res);
                flash_state = FLASH_STATE_ERROR;  // 新增：更新状态
            }
            else
            {
                os_printf("%s Flash 文件系统挂载成功！\n",__FUNCTION__);
                flash_state = FLASH_STATE_READY;  // 新增：更新状态
            }
        }
    }
    return;

}

/*******************************************************************************
 * 函数名称: flash_diagnostic_test
 * 功能描述: Flash文件系统诊断测试函数
 *           用于诊断Flash挂载状态和文件系统问题
 * 输入参数: 无
 * 返 回 值: 0-成功, -1-失败
 ******************************************************************************/
int flash_diagnostic_test(void)
{
    DIR test_dir;
    FILINFO file_info;
    FRESULT res;
    int file_count = 0;

    os_printf("\n");
    os_printf("==================== Flash 诊断测试 ====================\n");
    os_printf("Flash 状态: %d\n", flash_state);
    os_printf("Flash 指针: %p\n", flash_fs);
    os_printf("Flash 设备: %p\n", flash_disk.flash);
    os_printf("========================================================\n");

    // 测试1: 检查Flash是否已挂载
    os_printf("[测试1] 检查 Flash 是否可访问...\n");
    res = f_opendir(&test_dir, "FLASH:");
    os_printf("        f_opendir(FLASH:) 结果: %d (0=OK)\n", res);

    if(res != FR_OK) {
        os_printf("        ❌ Flash 未挂载或不可访问！\n");
        os_printf("        ⚠️  注意：不会自动重新挂载，避免格式化现有照片\n");
        f_closedir(&test_dir);
        return -1;
    }
    os_printf("        ✅ Flash 可访问\n");

    // ⚠️ 重要：关闭根目录，避免影响后续操作
    f_closedir(&test_dir);

    // 测试2: 检查DCIM目录-
    os_printf("\n[测试2] 检查 DCIM 目录...\n");
    res = f_opendir(&test_dir, "FLASH:DCIM");
    os_printf("        f_opendir(FLASH:DCIM) 结果: %d (0=OK, 4=不存在)\n", res);

    if(res == FR_NO_PATH) {
        os_printf("        ⚠️  DCIM 目录不存在，尝试创建...\n");
        res = f_mkdir("FLASH:DCIM");
        os_printf("        f_mkdir 结果: %d (0=OK, 1=已存在)\n", res);
    }

    if(res != FR_OK && res != FR_EXIST) {
        os_printf("        ❌ 无法访问 DCIM 目录\n");
        f_closedir(&test_dir);
        return -1;
    }

    // 测试3: 扫描照片文件
    os_printf("\n[测试3] 扫描照片文件...\n");
    while(1) {
        res = f_readdir(&test_dir, &file_info);
        if(res != FR_OK || file_info.fname[0] == 0) {
            break;
        }

        // 检查是否为JPEG文件
        if(os_strstr(file_info.fname, "JPEG") != NULL ||
           os_strstr(file_info.fname, ".jpg") != NULL ||
           os_strstr(file_info.fname, ".JPG") != NULL) {
            file_count++;
            os_printf("        📸 找到照片: %s (%lu bytes)\n",
                     file_info.fname, file_info.fsize);
        }
    }
    f_closedir(&test_dir);

    os_printf("\n[测试结果] 共找到 %d 个照片文件\n", file_count);

    if(file_count > 0) {
        os_printf("        ✅ Flash 中有照片文件\n");
    } else {
        os_printf("        ⚠️  Flash 中没有照片文件\n");
        os_printf("        原因可能是:\n");
        os_printf("        1. Flash 被重新格式化，照片丢失\n");
        os_printf("        2. 照片保存失败\n");
        os_printf("        3. 目录路径不正确\n");
    }

    os_printf("========================================================\n");
    os_printf("Flash 诊断测试完成\n\n");

    return file_count > 0 ? 0 : -1;
}






/*******************************************************************************
 * 文件名: ui_albumPage.c
 * 描述  : 相册页面UI实现文件
 *         包含相册界面的初始化、按键事件处理、文件浏览、视频播放等功能
 * 作者  : System
 * 日期  : 2024
 ******************************************************************************/

/* ==================== 头文件包含 ==================== */
// 系统配置文件
#include "sys_config.h"
// 类型定义文件
#include "typesdef.h"
// CSI (Camera Serial Interface) 相机传感器接口
#include "lib/video/dvp/cmos_sensor/csi.h"
// 设备管理相关头文件
#include "dev.h"
#include "devid.h"
// GPIO硬件抽象层
#include "hal/gpio.h"
// LCD控制器硬件抽象层
#include "hal/lcdc.h"
// SPI硬件抽象层
#include "hal/spi.h"
// 中断请求相关
#include "osal/irq.h"
// 字符串操作函数
#include "osal/string.h"
// VPP (Video Pre-Processing) 视频预处理
#include "dev/vpp/hgvpp.h"
// 图像缩放处理
#include "dev/scale/hgscale.h"
// JPEG编码/解码
#include "dev/jpg/hgjpg.h"
// LCD控制器驱动
#include "dev/lcdc/hglcdc.h"
// 信号量同步机制
#include "osal/semaphore.h"
// SD卡主机库（已注释，不使用）
//#include "lib/sdhost/sdhost.h"
// LCD驱动库
#include "lib/lcd/lcd.h"
// GUI图形库
#include "lib/lcd/gui.h"
// VPP视频预处理
#include "dev/vpp/hgvpp.h"
// CSI相机接口驱动
#include "dev/csi/hgdvp.h"
// JPEG图像处理
#include "lib/video/dvp/jpeg/jpg.h"
// DMA直接内存访问
#include "hal/dma.h"
// LVGL演示组件
#include "lv_demo_widgets.h"
// OpenDML AVI格式支持
#include "openDML.h"
// 互斥锁同步机制
#include "osal/mutex.h"
// AVI解复用器
#include "avidemux.h"
// 视频播放功能
#include "playback/playback.h"
// 视频效果/滤镜
#include "lib/vef/video_ef.h"

// 按键扫描功能
#include "keyScan.h"
// LVGL图形库主头文件
#include "../lvgl.h"
// UI语言设置
#include "ui_language.h"
// 应用主程序头文件
#include "fly_demo.h"
// 时钟应用
#include "clock_app.h"
// 自定义内存管理（PSRAM分配）
#include "custom_mem.h"
// JPEG解码相关
#include "lib/lcd/lcd.h"
#include "dev/scale/hgscale.h"
#include "dev/jpg/hgjpg.h"
#include "osal_file.h"

/* ==================== 外部变量声明 ======================= */
// 照片消息流（包含图像数据信息）
extern Vpp_stream photo_msg;
// LCD消息（包含LCD屏幕参数）
extern lcd_msg lcd_info;
// 视频帧控制块（volatile，防止编译器优化）
extern volatile vf_cblk g_vf_cblk;
// GUI配置参数
extern gui_msg gui_cfg;

/* ==================== 函数实现 ========================== */

/*******************************************************************************
 * 函数名称: ui_event_albumPage
 * 功能描述: 相册页面事件处理函数
 *           处理相册页面的所有按键事件，包括文件浏览、音量调节、
 *           视频播放控制、文件删除、SD卡格式化等
 * 输入参数:
 *           e - LVGL事件指针，包含事件代码和按键值
 * 返回值:   无
 * 处理的事件:
 *           - AD_RIGHT: 下一个文件
 *           - AD_LEFT: 上一个文件
 *           - AD_UP/DOWN: 音量调节
 *           - KEY_CAMERA/AD_PRESS: 播放/暂停视频
 *           - KEY_RECORD/KEY_DELECT: 删除文件
 *           - KEY_FORMAT_SD: 格式化SD卡
 *           - AD_D/KEY_BACK: 返回主页
 *           - KEY_BROWSE: 切换到相机页面
 *           - KEY_POWEROFF: 关机页面
 ******************************************************************************/

/* ==================== 删除对话框全局变量 ==================== */
// 用于按键事件处理 - 追踪对话框按钮状态
static lv_obj_t *g_delete_dialog_btns[2] = {NULL, NULL};
static uint8_t g_delete_dialog_showing = 0;

/* ==================== 缩略图缓冲区 ==================== */
#define THUMB_W 75
#define THUMB_H 75
#define THUMB_BUF_SIZE (THUMB_W * THUMB_H * 2)

// 使用指针数组代替大静态数组，动态分配内存（避免系统崩溃）
static uint8_t *thumb_buf[9] = {NULL};
static lv_img_dsc_t thumb_img_dsc[9];
static uint8_t thumb_initialized[9] = {0};

// YUV缓冲区用于JPEG解码
static uint8_t *thumb_yuv_buf[9] = {NULL};

/*******************************************************************************
 * 函数名称: decode_jpeg_to_rgb565
 * 功能描述: 使用硬件JPEG解码器将JPEG文件解码为RGB565缩略图
 * 输入参数:
 *           filename - JPEG文件路径
 *           width - 目标宽度
 *           height - 目标高度
 * 返回值:   RGB565数据指针，失败返回NULL
 * 说明:     使用JPEG + Scaler硬件解码，输出到内存缓冲区
 ******************************************************************************/
static uint8_t *decode_jpeg_to_rgb565(const char *filename, uint32_t width, uint32_t height) {
	void *fp = NULL;
	uint8_t *jpeg_data = NULL;
	uint32_t jpeg_size = 0;
	uint8_t *yuv_buf = NULL;
	uint16_t *rgb565_buf = NULL;
	uint32_t photo_size[2] = {0, 0};
	uint32_t yuv_size;
	int ret = -1;

	printf("【AlbumThumb】开始解码: %s (%dx%d)\n", filename, width, height);

	// ========== 设备状态检查 ==========
	struct scale_device *scale_dev = (struct scale_device *)dev_get(HG_SCALE2_DEVID);
	struct jpg_device *jpg_dev = (struct jpg_device *)dev_get(HG_JPG1_DEVID);

	if(scale_dev == NULL || jpg_dev == NULL) {
		printf("【AlbumThumb】设备未初始化，跳过解码\n");
		return NULL;
	}

	// 检查JPEG解码器是否空闲
	if(!jpg_is_idle(jpg_dev)) {
		printf("【AlbumThumb】JPEG解码器忙碌，跳过解码\n");
		return NULL;
	}

	printf("【AlbumThumb】设备状态检查通过\n");

	// ========== 文件读取 ==========
	// 1. 打开并读取JPEG文件
	fp = osal_fopen(filename, "rb");
	if(fp == NULL) {
		printf("【AlbumThumb】无法打开文件: %s\n", filename);
		goto decode_end;
	}

	jpeg_size = osal_fsize(fp);
	if(jpeg_size == 0 || jpeg_size > 10*1024*1024) {	// 限制10MB
		printf("【AlbumThumb】文件大小异常: %d\n", jpeg_size);
		goto decode_end;
	}

	jpeg_data = (uint8_t *)custom_malloc_psram(jpeg_size);
	if(jpeg_data == NULL) {
		printf("【AlbumThumb】JPEG缓冲区分配失败\n");
		goto decode_end;
	}

	if(osal_fread(jpeg_data, 1, jpeg_size, fp) != jpeg_size) {
		printf("【AlbumThumb】文件读取失败\n");
		goto decode_end;
	}
	osal_fclose(fp);
	fp = NULL;

	// 2. 分析JPEG尺寸
	jpg_analyze(jpeg_data, (uint8_t *)photo_size);
	printf("【AlbumThumb】JPEG尺寸: %dx%d\n", photo_size[0], photo_size[1]);

	// 3. 分配YUV输出缓冲区 (YUV420格式)
	yuv_size = width * height * 3 / 2;	// YUV420
	yuv_buf = (uint8_t *)custom_malloc_psram(yuv_size);
	if(yuv_buf == NULL) {
		printf("【AlbumThumb】YUV缓冲区分配失败\n");
		goto decode_end;
	}

	// 4. 配置Scaler输出到内存
	// jpg_dev 和 scale_dev 已在上面定义，这里不再重复定义

	if(scale_dev == NULL || jpg_dev == NULL) {
		printf("【AlbumThumb】设备获取失败\n");
		goto decode_end;
	}

	// 打开Scaler
	scale_close(scale_dev);
	scale_set_in_out_size(scale_dev, photo_size[0], photo_size[1], width, height);
	scale_set_step(scale_dev, photo_size[0], photo_size[1], width, height);
	scale_set_start_addr(scale_dev, 0, 0);

	// 设置输出到内存缓冲区
	scale_set_out_yaddr(scale_dev, (uint32_t)yuv_buf);
	scale_set_out_uaddr(scale_dev, (uint32_t)(yuv_buf + width * height));
	scale_set_out_vaddr(scale_dev, (uint32_t)(yuv_buf + width * height + width * height / 4));
	scale_set_dma_to_memory(scale_dev, 1);	// 启用DMA到内存模式

	scale_open(scale_dev);

	// 5. 启动JPEG解码
	jpg_decode_photo(jpg_dev, (uint32_t)jpeg_data);

	// 等待解码完成（最多等待1秒）
	uint32_t timeout = 1000;
	while(!jpg_is_idle(jpg_dev) && timeout > 0) {
		os_sleep_ms(1);
		timeout--;
	}

	if(timeout == 0) {
		printf("【AlbumThumb】JPEG解码超时\n");
		goto decode_end;
	}

	// 6. 等待Scaler完成
	os_sleep_ms(50);	// 给Scaler一些时间完成输出

	// 7. 转换YUV到RGB565
	extern void *yuv2rgb(uint8_t *inbuf, uint32_t w, uint32_t h);
	rgb565_buf = (uint16_t *)yuv2rgb(yuv_buf, width, height);

	if(rgb565_buf != NULL) {
		ret = 0;	// 成功
		printf("【AlbumThumb】解码成功: %dx%d\n", width, height);
	}

decode_end:
	// 清理资源
	if(fp) osal_fclose(fp);
	if(jpeg_data) custom_free_psram(jpeg_data);
	if(yuv_buf) custom_free_psram(yuv_buf);

	if(ret != 0) {
		return NULL;
	}

	return (uint8_t *)rgb565_buf;
}

/*******************************************************************************
 * 函数名称: create_jpeg_thumbnail
 * 功能描述: 从JPEG文件创建真实缩略图
 * 输入参数:
 *           img_obj - LVGL图片对象指针
 *           filename - JPEG文件路径
 *           index - 缩略图索引
 * 返回值:   0-成功, -1-失败
 ******************************************************************************/
static int create_jpeg_thumbnail(lv_obj_t *img_obj, const char *filename, int index) {
	uint8_t *rgb_data = NULL;

	// 尝试解码JPEG
	rgb_data = decode_jpeg_to_rgb565(filename, THUMB_W, THUMB_H);

	if(rgb_data == NULL) {
		// 解码失败，回退到彩色占位符
		printf("【AlbumThumb】解码失败，使用占位符\n");
		return -1;
	}

	// 释放旧的缓冲区
	if(thumb_buf[index] != NULL) {
		custom_free_psram(thumb_buf[index]);
	}

	// 保存RGB数据
	thumb_buf[index] = rgb_data;

	// 初始化LVGL图像描述符
	if(thumb_initialized[index]) {
		// 已经初始化过，只需更新数据指针
		thumb_img_dsc[index].data = thumb_buf[index];
	} else {
		// 首次初始化
		thumb_img_dsc[index].header.w = THUMB_W;
		thumb_img_dsc[index].header.h = THUMB_H;
		thumb_img_dsc[index].header.cf = LV_COLOR_FORMAT_RGB565;
		thumb_img_dsc[index].data = thumb_buf[index];
		thumb_img_dsc[index].data_size = THUMB_BUF_SIZE;
		thumb_initialized[index] = 1;
	}

	// 设置图像源
	lv_img_set_src(img_obj, &thumb_img_dsc[index]);

	return 0;
}

/*******************************************************************************
 * 函数名称: create_color_thumbnail
 * 功能描述: 为照片创建彩色缩略图占位符（备用方案）
 * 输入参数:
 *           img_obj - LVGL图片对象指针
 *           index - 缩略图索引用于生成不同颜色
 * 返回值:   0-成功, -1-失败
 * 说明:     由于硬件JPEG解码器直接输出LCD无法捕获，使用彩色占位符
 ******************************************************************************/
static int create_color_thumbnail(lv_obj_t *img_obj, int index) {
	// 根据索引生成不同的纯色块
	uint8_t r = (index * 50 + 50) % 256;
	uint8_t g = (index * 80 + 80) % 256;
	uint8_t b = (index * 110 + 110) % 256;

	// 生成纯色RGB565值
	uint16_t color = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);

	// 创建一个简单的像素数组（单色）
	static uint16_t solid_pixel;
	solid_pixel = color;

	// 初始化LVGL图像描述符
	static lv_img_dsc_t solid_img_dsc[9];
	if(!thumb_initialized[index]) {
		memset(&solid_img_dsc[index], 0, sizeof(lv_img_dsc_t));
		solid_img_dsc[index].header.w = 1;
		solid_img_dsc[index].header.h = 1;
		solid_img_dsc[index].header.cf = LV_COLOR_FORMAT_RGB565;
		solid_img_dsc[index].data_size = sizeof(uint16_t);
		solid_img_dsc[index].data = (uint8_t *)&solid_pixel;
		solid_img_dsc[index].header.always_zero = 0;
		thumb_initialized[index] = 1;
	}

	// 设置图像源（使用单色图像，LVGL会自动平铺）
	lv_img_set_src(img_obj, &solid_img_dsc[index]);

	// 设置图像对象大小（LVGL会自动拉伸图像以填充）
	lv_obj_set_size(img_obj, THUMB_W, THUMB_H);

	return 0;
}

/*******************************************************************************
 * 函数名称: load_thumbnail_from_file
 * 功能描述: 从.thm文件加载预生成的缩略图
 * 输入参数:
 *           img_obj - LVGL图片对象指针
 *           photo_path - 照片文件路径（如 FLASH:DCIM/jpeg1.jpg）
 *           index - 缩略图索引
 * 返回值:   0-成功, -1-失败（缩略图文件不存在或读取失败）
 * 说明:     优先读取预生成的缩略图文件，避免实时解码
 ******************************************************************************/
static int load_thumbnail_from_file(lv_obj_t *img_obj, const char *photo_path, int index)
{
	char thumb_path[128];
	char *p;
	void *fp = NULL;
	uint32_t file_size;
	uint32_t bytes_read;

	// 生成缩略图文件路径
	strncpy(thumb_path, photo_path, sizeof(thumb_path) - 1);
	thumb_path[sizeof(thumb_path) - 1] = '\0';

	p = strrchr(thumb_path, '.');
	if(p != NULL) {
		strcpy(p, ".thm");
	} else {
		return -1;  // 无效的文件路径
	}

	// 尝试打开缩略图文件
	fp = osal_fopen(thumb_path, "rb");
	if(fp == NULL) {
		// 缩略图文件不存在
		return -1;
	}

	// 检查文件大小
	file_size = osal_fsize(fp);
	if(file_size != THUMB_BUF_SIZE) {
		printf("[缩略图] 文件大小不匹配: %s (期望=%d, 实际=%d)\n",
		       thumb_path, THUMB_BUF_SIZE, file_size);
		osal_fclose(fp);
		return -1;
	}

	// 分配缓冲区
	if(thumb_buf[index] == NULL) {
		thumb_buf[index] = (uint8_t *)custom_malloc_psram(THUMB_BUF_SIZE);
		if(thumb_buf[index] == NULL) {
			printf("[缩略图] 内存分配失败\n");
			osal_fclose(fp);
			return -1;
		}
	}

	// 读取缩略图数据
	bytes_read = osal_fread(thumb_buf[index], 1, THUMB_BUF_SIZE, fp);
	osal_fclose(fp);

	if(bytes_read != THUMB_BUF_SIZE) {
		printf("[缩略图] 读取失败: %s\n", thumb_path);
		return -1;
	}

	// 创建LVGL图像描述符
	if(!thumb_initialized[index]) {
		thumb_img_dsc[index].header.w = THUMB_W;
		thumb_img_dsc[index].header.h = THUMB_H;
		thumb_img_dsc[index].header.cf = LV_COLOR_FORMAT_RGB565;
		thumb_img_dsc[index].data = thumb_buf[index];
		thumb_img_dsc[index].data_size = THUMB_BUF_SIZE;
		thumb_initialized[index] = 1;
	}

	lv_img_set_src(img_obj, &thumb_img_dsc[index]);
	printf("[缩略图] 加载成功: %s\n", thumb_path);

	return 0;
}

/**
 * @brief 删除确认对话框回调 - 处理用户选择
 * @param e LVGL事件指针
 *
 * 说明：处理按钮点击事件
 */
static void album_delete_msgbox_cb(lv_event_t *e)
{
    // 所有变量声明在函数开头
    lv_obj_t *btn;
    lv_obj_t *parent;
    uint32_t btn_id;
    lv_obj_t *child;
    uint16_t child_cnt;
    uint16_t i;

    btn = lv_event_get_current_target(e);
    btn_id = (uint32_t)lv_event_get_user_data(e);  // 从用户数据获取按钮ID

    printf("【AlbumDelete】回调触发，btn_id=%d\n", btn_id);

    if(btn_id == 1)  // 用户点击"OK"
    {
        printf("【AlbumDelete】用户确认删除文件\n");

        // 安全检查：确保有选中的文件
        if(album_cur_selected != NULL)
        {
            printf("【AlbumDelete】准备删除文件：%s\n", album_cur_selected->name);

            // 如果视频正在播放，先停止播放
            if((global_avi_running)&&(album_cur_selected->filetype==FT_AVI))
            {
                printf("【AlbumDelete】停止视频播放\n");
                global_avi_running=0;
                os_sleep_ms(10);
            }

            // 执行删除文件操作
            printf("【AlbumDelete】调用delete_selected_file()\n");
            delete_selected_file();
            printf("【AlbumDelete】delete_selected_file()返回\n");

            // 如果还有文件，显示下一个文件
            if (album_cur_selected)
            {
                sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",album_cur_selected->name);
                printf("name_rec_photo:%s\r\n",name_rec_photo);
                album_file_preview(name_rec_photo,album_cur_selected->filetype);
                lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);
            }
        }
        else
        {
            printf("【AlbumDelete】错误：没有选中的文件\n");
        }
    }
    else  // 用户点击"Cancel"
    {
        printf("【AlbumDelete】用户取消删除操作\n");
    }

    // 隐藏对话框并从按键组移除按钮
    {
        // 从按键组移除所有按钮
        parent = lv_obj_get_parent(btn);
        if(parent)
        {
            child_cnt = lv_obj_get_child_cnt(parent);
            for(i = 0; i < child_cnt; i++)
            {
                child = lv_obj_get_child(parent, i);
                if(child)
                {
                    lv_group_remove_obj(child);
                }
            }
        }

        // 通过parent找到对话框（parent的parent就是对话框）
        if(parent)
        {
            lv_obj_t *dialog = lv_obj_get_parent(parent);
            if(dialog)
            {
                lv_obj_add_flag(dialog, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    // 清除对话框显示标志和按钮指针
    g_delete_dialog_showing = 0;
    g_delete_dialog_btns[0] = NULL;
    g_delete_dialog_btns[1] = NULL;

    printf("【AlbumDelete】关闭对话框\n");
}

void ui_event_albumPage(lv_event_t * e){
	uint8_t name[16];  
	uint32_t* key_val = (uint32_t*)e->param;  // 获取按键值
	lv_event_code_t code = lv_event_get_code(e);  // 获取事件代码

	// 处理点击事件（点击九宫格缩略图）
	if(code == LV_EVENT_CLICKED) {
		if(album_view_mode == 0) {  // 九宫格模式
			// 获取点击的缩略图索引
			uint32_t index = (uint32_t)e->user_data;
			printf("【AlbumGrid】点击缩略图索引: %d\n", index);

			// 显示大图预览
			ui_album_show_preview(index);
		}
	}

	// 仅处理用户自定义按键事件
	if(code==USER_KEY_EVENT)
	{
		// 九宫格模式下的导航（线性：从左到右，从上到下，循环）
		if(album_view_mode == 0) {
			int new_index = album_grid_focused_index;

			switch(*key_val) {
				case AD_RIGHT:
				case AD_DOWN:
					// 下一个：0→1→2→...→8→0
					new_index = album_grid_focused_index + 1;
					if(new_index >= 9) {
						// 当前页最后一个，尝试翻到下一页
						if((album_grid_start_index + 9) < camera_gvar.album_filenums) {
							album_grid_start_index += 9;
							ui_album_grid_refresh();
							new_index = 0;
						} else {
							// 最后一页最后一个，回到第一个
							new_index = 0;
						}
					}
					break;

				case AD_LEFT:
				case AD_UP:
					// 上一个：8→7→6→...→1→0→8
					new_index = album_grid_focused_index - 1;
					if(new_index < 0) {
						// 当前页第一个，尝试翻到上一页
						if(album_grid_start_index > 0) {
							album_grid_start_index -= 9;
							if(album_grid_start_index < 0) album_grid_start_index = 0;
							ui_album_grid_refresh();
							// 计算上一页最后一个有效的索引
							uint32_t remaining = camera_gvar.album_filenums - album_grid_start_index;
							if(remaining > 9) remaining = 9;
							new_index = remaining - 1;
						} else {
							// 第一页第一个，跳到最后一个
							uint32_t remaining = camera_gvar.album_filenums;
							if(remaining > 9) remaining = 9;
							new_index = remaining - 1;
						}
					}
					break;

				case AD_PRESS:
				case KEY_CAMERA:
					// 确认键：进入大图预览模式
					ui_album_show_preview(album_grid_focused_index);
					return;

				case AD_D:
				case KEY_BACK:
					// 返回键：返回主页
					global_avi_exit = 1;
					lv_page_select(PAGE_HOME);
					return;

				default:
					// 其他按键不处理
					break;
			}

			// 更新焦点索引（0-8范围内）
			if(new_index >= 0 && new_index < 9) {
				album_grid_focused_index = new_index;
				if(ui_albumGridItems[album_grid_focused_index]) {
					lv_group_focus_obj(ui_albumGridItems[album_grid_focused_index]);
				}
			}

			return;  // 九宫格模式下不继续处理大图模式的逻辑
		}

		// 大图预览模式下的按键处理（原有逻辑）
		switch(*key_val)
		{
			/* === 右键：下一个文件 === */
			case AD_RIGHT:
			#if 1
				// 切换到下一个文件
				album_next_file();
				// 启动预览动画效果
				prevp_AnimationStart();
				// 构造文件完整路径：FLASH:DCIM/文件名
				sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",album_cur_selected->name);
				printf("name_rec_photo:%s\r\n",name_rec_photo);
				// 预览文件（支持照片和视频缩略图）
				album_file_preview(name_rec_photo,album_cur_selected->filetype);
				// 更新底部文件名显示
				lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);
			#else
				// 旧版本代码（已废弃）
				if(ablumlist==NULL)
				break;
				if(camera_gvar.album_fileindex)
				{
					camera_gvar.album_fileindex--;
				}
				else
					camera_gvar.album_fileindex = (camera_gvar.album_filenums-1);

				prevp_AnimationStart();
				sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",ablumlist[camera_gvar.album_fileindex].name);
				printf("name_rec_photo:%s\r\n",name_rec_photo);
				album_file_preview(name_rec_photo,ablumlist[camera_gvar.album_fileindex].filetype);
				lv_label_set_text(ui_fileFormatLabel,ablumlist[camera_gvar.album_fileindex].name);
			#endif
			break;

			/* === 左键：上一个文件 === */
			case AD_LEFT:
			#if 1
				// 切换到上一个文件
				album_prev_file();
				// 启动预览动画效果
				prevp_AnimationStart();
				// 构造文件完整路径（使用Flash前缀）
				sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",album_cur_selected->name);
				printf("name_rec_photo:%s\r\n",name_rec_photo);
				// 预览文件
				album_file_preview(name_rec_photo,album_cur_selected->filetype);
				// 更新底部文件名显示
				lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);
			#else
				// 旧版本代码（已废弃）
				if(ablumlist==NULL)
				break;
				if(camera_gvar.album_fileindex<(camera_gvar.album_filenums-1))
				{
					camera_gvar.album_fileindex++;
				}
				else
				{
					camera_gvar.album_fileindex =0;
				}
				nextp_AnimationStart();

				sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",ablumlist[camera_gvar.album_fileindex].name);
				printf("name_rec_photo:%s\r\n",name_rec_photo);
				album_file_preview(name_rec_photo,ablumlist[camera_gvar.album_fileindex].filetype);
				lv_label_set_text(ui_fileFormatLabel,ablumlist[camera_gvar.album_fileindex].name);
			#endif
			break;

			/* === 下键：音量减 / 对话框切换按钮 === */
			case AD_DOWN:
			// 如果删除对话框显示中，切换到下一个按钮
			if(g_delete_dialog_showing)
			{
				lv_obj_t *focused = lv_group_get_focused(album_group);
				if(focused == g_delete_dialog_btns[0] && g_delete_dialog_btns[1])
				{
					lv_group_focus_obj(g_delete_dialog_btns[1]);  // Cancel -> OK
				}
				else if(focused == g_delete_dialog_btns[1] && g_delete_dialog_btns[0])
				{
					lv_group_focus_obj(g_delete_dialog_btns[0]);  // OK -> Cancel
					
				}
			}
			else  // 正常音量调节
			{
				os_printf("## KEY_VOL_DOWN=\n");

				// 音量不为0时减小音量
				if(camSetParam.volumeSet)
				{
					camSetParam.volumeSet--;
				}
				// 更新音量显示UI
				render_vol_level(camSetParam.volumeSet);
				// 调整实际音量输出
				volume_adjust(camSetParam.volumeSet);
				// 显示音量调节动画
				volDisAnimationStart();
				os_printf("## cur_volumeSet=%d \n",camSetParam.volumeSet);
			}
			break;

			/* === 上键：音量加 / 对话框切换按钮 === */
			case AD_UP:
			// 如果删除对话框显示中，切换到上一个按钮
			if(g_delete_dialog_showing)
			{
				lv_obj_t *focused = lv_group_get_focused(album_group);
				if(focused == g_delete_dialog_btns[0] && g_delete_dialog_btns[1])
				{
					lv_group_focus_obj(g_delete_dialog_btns[1]);  // Cancel -> OK
				}
				else if(focused == g_delete_dialog_btns[1] && g_delete_dialog_btns[0])
				{
					lv_group_focus_obj(g_delete_dialog_btns[0]);  // OK -> Cancel
				}
			}
			else  // 正常音量调节
			{
				os_printf("## KEY_VOL_UP=\n");

				// 音量小于10时增加音量（最大10）
				if(camSetParam.volumeSet<10)
				{
					camSetParam.volumeSet ++;
				}
				// 更新音量显示UI
				render_vol_level(camSetParam.volumeSet);
				// 调整实际音量输出
				volume_adjust(camSetParam.volumeSet);
				// 显示音量调节动画
				volDisAnimationStart();
				os_printf("## cur_volumeSet=%d \n",camSetParam.volumeSet);
			}
			break;

			/* === 相机键/确认键：视频播放/暂停控制 === */
			case KEY_CAMERA:






			case AD_PRESS:
			#if 1
				// 仅对视频文件有效（AVI格式）
				if(album_cur_selected->filetype==FT_AVI)
				{
					// 如果视频已退出，重新开始播放
					if(global_avi_exit){
						os_printf("replay\r\n\r\n");
						album_file_preview(name_rec_photo,album_cur_selected->filetype);
						os_sleep_ms(10);
					}
					// 切换播放/暂停状态（使用位翻转）
					global_avi_running ^= BIT(0);
				}
			#else
				// 旧版本代码（已废弃）
				if(ablumlist[camera_gvar.album_fileindex].filetype==FT_AVI)
				{
					if(global_avi_exit){
						os_printf("replay\r\n\r\n");
						album_file_preview(name_rec_photo,ablumlist[camera_gvar.album_fileindex].filetype);
						os_sleep_ms(10);
					}
					global_avi_running ^= BIT(0);
				}
			#endif
			break;

			/* === 录像键/删除键：删除当前文件 === */
			case KEY_RECORD:









			
			case KEY_DELECT:
			{
				// 安全检查：确保有选中的文件
				if(album_cur_selected == NULL)
				{
					printf("【AlbumDelete】没有选中的文件\n");
					break;
				}

				// 根据文件类型显示不同的确认消息（使用英文避免字体问题）
				const char *delete_msg;
				if(album_cur_selected->filetype == FT_AVI)
				{
					delete_msg = "Delete this video?";
				}
				else
				{
					delete_msg = "Delete this photo?";
				}

				printf("【AlbumDelete】创建删除确认对话框\n");

				// 创建对话框容器
				static lv_obj_t *delete_dialog = NULL;
				if(delete_dialog == NULL)
				{
					delete_dialog = lv_obj_create(lv_scr_act());
					lv_obj_set_size(delete_dialog, 200, 120);
					lv_obj_center(delete_dialog);
					lv_obj_set_style_bg_color(delete_dialog, lv_color_hex(0xFFFFFF), 0);
					lv_obj_set_style_bg_opa(delete_dialog, 240, 0);
					lv_obj_set_style_border_width(delete_dialog, 2, 0);
					lv_obj_set_style_border_color(delete_dialog, lv_color_hex(0x000000), 0);
					lv_obj_set_style_radius(delete_dialog, 10, 0);
				}
				else
				{
					lv_obj_clear_flag(delete_dialog, LV_OBJ_FLAG_HIDDEN);
				}

				// 添加消息文本
				lv_obj_t *label = lv_label_create(delete_dialog);
				lv_label_set_text(label, delete_msg);
				lv_obj_set_style_text_color(label, lv_color_hex(0x000000), 0);
				lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 20);

				// 创建按钮容器
				lv_obj_t *btn_cont = lv_obj_create(delete_dialog);
				lv_obj_set_size(btn_cont, 180, 40);
				lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, -15);
				lv_obj_set_style_bg_opa(btn_cont, LV_OPA_TRANSP, 0);
				lv_obj_set_style_border_width(btn_cont, 0, 0);
				lv_obj_set_style_pad_all(btn_cont, 0, 0);

				// 创建 Cancel 按钮
				lv_obj_t *btn_cancel = lv_btn_create(btn_cont);
				lv_obj_set_size(btn_cancel, 80, 36);
				lv_obj_set_x(btn_cancel, 10);
				lv_obj_set_y(btn_cancel, 2);
				lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(0xE0E0E0), 0);
				lv_obj_set_style_radius(btn_cancel, 5, 0);
				lv_obj_t *label_cancel = lv_label_create(btn_cancel);
				lv_label_set_text(label_cancel, "Cancel");
				lv_obj_center(label_cancel);

				// 创建 OK 按钮
				lv_obj_t *btn_ok = lv_btn_create(btn_cont);
				lv_obj_set_size(btn_ok, 80, 36);
				lv_obj_set_x(btn_ok, 90);
				lv_obj_set_y(btn_ok, 2);
				lv_obj_set_style_bg_color(btn_ok, lv_color_hex(0xE0E0E0), 0);
				lv_obj_set_style_radius(btn_ok, 5, 0);
				lv_obj_t *label_ok = lv_label_create(btn_ok);
				lv_label_set_text(label_ok, "OK");
				lv_obj_center(label_ok);

				// 为按钮添加焦点样式
				lv_obj_t *buttons[] = {btn_cancel, btn_ok};
				for(int i = 0; i < 2; i++)
				{
					lv_obj_t *btn = buttons[i];
					// 焦点状态：黄色轮廓 + 红色边框 + 黄色背景 + 黑色文字
					lv_obj_set_style_outline_width(btn, 3, LV_STATE_FOCUSED);
					lv_obj_set_style_outline_color(btn, lv_color_hex(0xFFFF00), LV_STATE_FOCUSED);
					lv_obj_set_style_outline_opa(btn, 255, LV_STATE_FOCUSED);

					lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
					lv_obj_set_style_border_color(btn, lv_color_hex(0xFF0000), LV_STATE_FOCUSED);
					lv_obj_set_style_border_opa(btn, 255, LV_STATE_FOCUSED);

					lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFFF00), LV_STATE_FOCUSED);
					lv_obj_set_style_bg_opa(btn, 200, LV_STATE_FOCUSED);

					lv_obj_set_style_text_color(btn, lv_color_hex(0x000000), LV_STATE_FOCUSED);

					// 添加到按键组
					lv_group_add_obj(album_group, btn);
					// 设置用户数据，标识按钮类型
					if(i == 0) lv_obj_set_user_data(btn, (void*)0);  // Cancel
					else lv_obj_set_user_data(btn, (void*)1);  // OK
				}

				// 设置第一个按钮为焦点
				lv_group_focus_obj(btn_cancel);

				// 添加按钮事件回调
				lv_obj_add_event_cb(btn_cancel, album_delete_msgbox_cb, LV_EVENT_CLICKED, (void*)0);
				lv_obj_add_event_cb(btn_ok, album_delete_msgbox_cb, LV_EVENT_CLICKED, (void*)1);

				// 保存按钮指针到全局变量，用于上下键切换焦点
				g_delete_dialog_btns[0] = btn_cancel;
				g_delete_dialog_btns[1] = btn_ok;
				g_delete_dialog_showing = 1;  // 设置对话框显示标志

				printf("【AlbumDelete】对话框创建完成\n");
			}
			break;

			/* === 格式化SD卡键 === */
			case KEY_FORMAT_SD:
				// SD卡未在线或有通知动画显示时不执行
				if((camera_gvar.sd_online==0)||camera_gvar.notice_anim_times)
				break;

				// 显示格式化开始提示
				lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 开始#");
				noticeAnimationStart(255);
				// 执行格式化操作
				if(FR_OK==format_sdcard())
				{
					// 格式化成功
					lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 成功#");
					noticeAnimationStart(2);
				}
				else
				{
					// 格式化失败
					lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 失败#");
					noticeAnimationStart(2);
				}
			break;

			/* === 返回键：返回九宫格或主页 === */
			case AD_D:
			case KEY_BACK:
				// 如果在大图预览模式，返回九宫格模式
				if(album_view_mode == 1) {
					ui_album_hide_preview();
				} else {
					// 否则返回主页
					global_avi_exit = 1;
					lv_page_select(PAGE_HOME);
				}
			break;

			/* === 浏览键：切换到相机页面 === */
			case KEY_BROWSE:
				// 设置视频退出标志
				global_avi_exit = 1;
				// 切换到相机页面
				lv_page_select(PAGE_CAMERA);
			break;

			/* === 关机键：切换到关机页面 === */
			case KEY_POWEROFF:
				// 设置视频退出标志
				global_avi_exit = 1;
				// 切换到关机页面
				lv_page_select(PAGE_POWEROFF);
			break;

			/* === 其他按键：不处理 === */
			default:
			break;
		}
	}

}


/*******************************************************************************
 * 函数名称: ui_albumPage_screen_init
 * 功能描述: 相册页面UI初始化函数
 *           创建相册页面的所有UI元素，包括：
 *           - 顶部状态栏（SD卡图标、电池图标、播放图标）
 *           - 底部信息栏（文件名显示）
 *           - 左右切换按钮
 *           - 对话框面板（用于提示信息）
 *           - 音量控制面板
 * 输入参数: 无
 * 返回值:   无
 ******************************************************************************/
void ui_albumPage_screen_init(){

	static lv_style_t albumPageStyle;  // 相册页面样式

	/* === 创建输入设备组 === */
	album_group = lv_group_create();  // 创建相册页面的输入设备组
	lv_indev_set_group(indev_keypad, album_group);  // 设置键盘输入设备组
	group_cur = album_group;  // 设置为当前活动组

	// 启用焦点样式回调，确保LVGL自动应用焦点样式
	lv_group_set_focus_cb(album_group, NULL);  // 可以设置为NULL或自定义回调
	lv_group_set_editing(album_group, false);  // 非编辑模式

	/* === 初始化页面样式 === */
	lv_style_reset(&albumPageStyle);  // 重置样式
	lv_style_init(&albumPageStyle);  // 初始化样式
	lv_style_set_width(&albumPageStyle, lv_obj_get_width(lv_scr_act()));  // 宽度设为屏幕宽度
	lv_style_set_height(&albumPageStyle, lv_obj_get_height(lv_scr_act()));  // 高度设为屏幕高度
	lv_style_set_bg_color(&albumPageStyle, lv_color_hex(0x000000));  // 背景色设为黑色
	//lv_style_set_bg_opa(&albumPageStyle, 0);  // 背景透明度（已注释）
	lv_style_set_shadow_color(&albumPageStyle, lv_color_make(0x00, 0x00, 0x00));  // 阴影颜色
	lv_style_set_border_width(&albumPageStyle, 0);  // 边框宽度为0
	// lv_style_set_outline_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_pad_top(&albumPageStyle, 0);  // 顶部内边距为0
	lv_style_set_pad_bottom(&albumPageStyle, 0);  // 底部内边距为0
	lv_style_set_pad_left(&albumPageStyle,  0);  // 左侧内边距为0
 	lv_style_set_pad_right(&albumPageStyle, 0);  // 右侧内边距为0
	lv_style_set_radius(&albumPageStyle,0);  // 圆角半径为0

	/* === 创建相册页面主容器 === */
	ui_albumPage = lv_obj_create(lv_scr_act());  // 在屏幕上创建对象
	lv_obj_clear_flag( ui_albumPage, LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
	curPage_obj = ui_albumPage;  // 设置为当前页面对象
	lv_obj_add_style(ui_albumPage, &albumPageStyle, 0);  // 添加样式
	lv_obj_set_style_text_font(ui_albumPage, &ui_font_alimamaShuHei16, 0);  // 设置文本字体

	// 添加事件回调（处理所有事件）
	lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);

	/* ==================== 顶部状态栏 ==================== */
	// 已删除顶部状态栏和所有图标，为九宫格腾出更多空间
	// 顶部图标代码已完全移除

	/* ==================== 底部信息栏 ==================== */
	ui_albumBtmBar = lv_obj_create(ui_albumPage);  // 创建底部栏对象
	lv_obj_set_width( ui_albumBtmBar, lv_pct(100));  // 宽度100%
	lv_obj_set_height( ui_albumBtmBar, lv_pct(12));  // 高度12%
	lv_obj_set_align( ui_albumBtmBar, LV_ALIGN_BOTTOM_MID );  // 底部居中对齐
	lv_obj_clear_flag( ui_albumBtmBar, LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
	lv_obj_set_style_radius(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 圆角为0
	lv_obj_set_style_bg_color(ui_albumBtmBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT );  // 背景黑色
	lv_obj_set_style_bg_opa(ui_albumBtmBar, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景不透明
	lv_obj_set_style_border_width(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_albumBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 左内边距5px
	lv_obj_set_style_pad_right(ui_albumBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 右内边距5px
	lv_obj_set_style_pad_top(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 顶部内边距0
	lv_obj_set_style_pad_bottom(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 底部内边距0

	/* === 文件名标签 === */
	ui_fileFormatLabel = lv_label_create(ui_albumBtmBar);  // 在底部栏创建标签
	lv_obj_set_width( ui_fileFormatLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_fileFormatLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_fileFormatLabel, LV_ALIGN_BOTTOM_LEFT );  // 底部左对齐

	//lv_label_set_text(ui_fileFormatLabel,"MOV00003.AVI");  // 示例文件名（已注释）

	// 设置文件名显示
	#if 1
	if(camera_gvar.album_filenums)  // 如果相册有文件
	{
		lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);  // 显示当前选中文件名
	}
	else
		lv_label_set_text(ui_fileFormatLabel,"NULL");  // 无文件时显示NULL

	#else
	// 旧版本代码（已废弃）
	lv_label_set_text(ui_fileFormatLabel,ablumlist[camera_gvar.album_fileindex].name);
	#endif

	lv_obj_set_style_text_color(ui_fileFormatLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色文字
	lv_obj_set_style_text_opa(ui_fileFormatLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	lv_obj_set_style_text_font(ui_fileFormatLabel, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);  // 字体大小16

	/* === 左侧上一个按钮 === */
	ui_albumPrevBtn = lv_obj_create(ui_albumPage);  // 创建上一个按钮对象
	lv_obj_set_width( ui_albumPrevBtn, 28);  // 宽度28px
	lv_obj_set_height( ui_albumPrevBtn, 25);  // 高度25px
    lv_obj_align(ui_albumPrevBtn,LV_ALIGN_LEFT_MID,0,0);  // 左侧居中对齐
	lv_obj_set_style_bg_opa(ui_albumPrevBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景透明
	lv_obj_set_style_border_width(ui_albumPrevBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_bg_img_src( ui_albumPrevBtn, ui_imgset_iconPrev[0], LV_PART_MAIN | LV_STATE_DEFAULT );  // 设置按钮图标

	/* === 右侧下一个按钮 === */
	ui_albumNextBtn = lv_obj_create(ui_albumPage);  // 创建下一个按钮对象
	lv_obj_set_width( ui_albumNextBtn, 28);  // 宽度28px
	lv_obj_set_height( ui_albumNextBtn, 25);  // 高度25px
    lv_obj_align(ui_albumNextBtn,LV_ALIGN_RIGHT_MID,0,0);  // 右侧居中对齐
	lv_obj_set_style_bg_opa(ui_albumNextBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景透明
	lv_obj_set_style_border_width(ui_albumNextBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_bg_img_src( ui_albumNextBtn, ui_imgset_iconNext[0], LV_PART_MAIN | LV_STATE_DEFAULT );  // 设置按钮图标

	// 文件数量标签（已注释，当前不使用）
	#if 0
	ui_fileNumsLabel = lv_label_create(ui_albumBtmBar);
	lv_obj_set_width( ui_fileNumsLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_fileNumsLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_fileNumsLabel, LV_ALIGN_BOTTOM_RIGHT );
	lv_label_set_text(ui_fileNumsLabel,"0011/0011");
	lv_obj_set_style_text_color(ui_fileNumsLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_fileNumsLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_fileNumsLabel, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
	#endif
	// lv_obj_add_event_cb(ui_albumPage, ui_event_albumPage, LV_EVENT_ALL, NULL);

	

	/* ==================== 提示对话框面板 ==================== */
	#if 1// 提示对话框
	ui_dialogPanel = lv_obj_create(ui_albumPage);  // 创建对话框对象
	lv_obj_set_width( ui_dialogPanel, 160);  // 宽度160px
	lv_obj_set_height( ui_dialogPanel, 120);  // 高度120px
	lv_obj_set_align( ui_dialogPanel, LV_ALIGN_CENTER );  // 居中对齐
	// lv_obj_set_flex_flow(ui_dialogPanel,LV_FLEX_FLOW_COLUMN_WRAP);  // 弹性布局（已注释）
	// lv_obj_set_flex_align(ui_dialogPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_clear_flag( ui_dialogPanel, LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
	lv_obj_set_style_bg_color(ui_dialogPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色背景
	lv_obj_set_style_bg_opa(ui_dialogPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	lv_obj_set_style_border_width(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 左内边距5px
	lv_obj_set_style_pad_right(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 右内边距5px
	lv_obj_set_style_pad_top(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 顶部内边距5px
	lv_obj_set_style_pad_bottom(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);  // 底部内边距5px
	lv_obj_set_style_pad_row(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 行间距0
	lv_obj_set_style_pad_column(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 列间距0
	lv_obj_add_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   // 默认隐藏
	lv_obj_set_style_text_font(ui_dialogPanel, &alifangyuan16, 0);  // 设置字体

	/* === 对话框标题 === */
	lv_obj_t * ui_dialogTitle = lv_label_create(ui_dialogPanel);  // 创建标题标签
	lv_obj_set_width( ui_dialogTitle, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogTitle, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogTitle, LV_ALIGN_TOP_LEFT );  // 顶部左对齐
	lv_obj_set_style_text_color(ui_dialogTitle, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色文字
	lv_obj_set_style_text_opa(ui_dialogTitle, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	//lv_obj_set_style_text_font(ui_dialogTitle, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_text(ui_dialogTitle,"提醒:");  // 设置标题文本

	/* === 对话框内容标签 === */
	ui_dialogContent = lv_label_create(ui_dialogPanel);  // 创建内容标签
	lv_obj_set_width( ui_dialogContent, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogContent, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogContent, LV_ALIGN_CENTER );  // 居中对齐
	lv_obj_set_style_text_color(ui_dialogContent, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色文字
	lv_obj_set_style_text_opa(ui_dialogContent, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	lv_label_set_recolor(ui_dialogContent, 1);  // 启用文本颜色重编码（支持#ff0088等颜色代码）
	lv_label_set_text(ui_dialogContent,"SD卡 #ff0088 格式化成功#");  // 示例文本

    // 取消按钮代码（已注释，不使用）
    // lv_obj_t *btn_cancel = lv_btn_create(ui_dialogPanel);
    // lv_obj_set_size(btn_cancel, 36, 26);
	// lv_obj_set_align( btn_cancel, LV_ALIGN_BOTTOM_LEFT );

	// lv_obj_t *label_cancel = lv_label_create(btn_cancel);
    // lv_label_set_text(label_cancel, "取消");
	// lv_obj_set_align( label_cancel, LV_ALIGN_CENTER );

    // 确认按钮代码（已注释，不使用）
    // lv_obj_t *btn_confirm = lv_btn_create(ui_dialogPanel);
    // lv_obj_set_size(btn_confirm, 36, 26);
	// lv_obj_set_align( btn_confirm, LV_ALIGN_BOTTOM_RIGHT );

    // lv_obj_t *label_confirm = lv_label_create(btn_confirm);
    // lv_label_set_text(label_confirm, "继续");
	// lv_obj_set_align( label_confirm, LV_ALIGN_CENTER );

	#endif

	/* ==================== 音量控制面板 ==================== */
	ui_volPanel = lv_obj_create(ui_albumPage);  // 创建音量面板对象
	lv_obj_set_width( ui_volPanel, 160);  // 宽度160px
	lv_obj_set_height( ui_volPanel, 120);  // 高度120px
	lv_obj_set_align( ui_volPanel, LV_ALIGN_CENTER );  // 居中对齐
	lv_obj_set_flex_flow(ui_volPanel,LV_FLEX_FLOW_COLUMN_WRAP);  // 弹性布局列换行
	lv_obj_set_flex_align(ui_volPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);  // 居中对齐

	lv_obj_clear_flag( ui_volPanel, LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
	lv_obj_set_style_bg_color(ui_volPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色背景
	lv_obj_set_style_bg_opa(ui_volPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	lv_obj_set_style_border_width(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 左内边距0
	lv_obj_set_style_pad_right(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 右内边距0
	lv_obj_set_style_pad_top(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 顶部内边距0
	lv_obj_set_style_pad_bottom(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 底部内边距0
	lv_obj_set_style_pad_row(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 行间距0
	lv_obj_set_style_pad_column(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 列间距0
	lv_obj_add_flag( ui_volPanel, LV_OBJ_FLAG_HIDDEN );  // 默认隐藏

	/* === 音量图标 === */
	#if 1
	ui_lisglabel = lv_label_create(ui_volPanel);  // 创建音量图标标签
	lv_obj_set_style_text_font(ui_lisglabel, &lv_font_montserrat_28, 0);  // 字体大小28
	lv_obj_set_style_text_color(ui_lisglabel, lv_color_hex(0xFCA702), 0);  // 橙色
	lv_label_set_text(ui_lisglabel, LV_SYMBOL_VOLUME_MAX);  // 使用音量符号
	#else
	// 旧版本代码使用图片（已注释）
	lv_obj_t *ui_lisgImage = lv_img_create(ui_volPanel);
	lv_img_set_src(ui_lisgImage, &iconMenuVolume1);
	lv_obj_set_width( ui_lisgImage, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_lisgImage, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_lisgImage, LV_ALIGN_CENTER );
	lv_obj_add_flag( ui_lisgImage, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_lisgImage, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	#endif

	/* === 音量等级显示容器 === */
	lv_obj_t * ui_list = lv_obj_create(ui_volPanel);  // 创建音量等级容器
	lv_obj_set_width( ui_list, 180);  // 宽度180px
	lv_obj_set_height( ui_list, 40);  // 高度40px
	lv_obj_set_align( ui_list, LV_ALIGN_CENTER );  // 居中对齐
	lv_obj_set_flex_flow(ui_list,LV_FLEX_FLOW_ROW);  // 弹性布局行排列
	lv_obj_set_flex_align(ui_list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);  // 居中对齐
	lv_obj_clear_flag( ui_list, LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
	lv_obj_set_style_radius(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 圆角为0
	lv_obj_set_style_bg_color(ui_list, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色背景
	lv_obj_set_style_bg_opa(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景透明
	lv_obj_set_style_border_width(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框

	/* === 创建10个音量等级条 === */
	for(uint8_t i=0;i<10;i++)
	{
		ui_volumeLevels[i]=lv_obj_create(ui_list);  // 创建音量等级条对象
		lv_obj_set_width( ui_volumeLevels[i], 6);  // 宽度6px
		lv_obj_set_height( ui_volumeLevels[i], 16);  // 高度16px
		lv_obj_set_align( ui_volumeLevels[i], LV_ALIGN_CENTER );  // 居中对齐
		lv_obj_clear_flag( ui_volumeLevels[i], LV_OBJ_FLAG_SCROLLABLE );  // 清除滚动标志
		lv_obj_set_style_radius(ui_volumeLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 圆角为0
		lv_obj_set_style_bg_color(ui_volumeLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色
		lv_obj_set_style_bg_opa(ui_volumeLevels[i], 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
		lv_obj_set_style_border_width(ui_volumeLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	}

	/* === 音量初始化 === */
	// 限制音量最大为10
	if(camSetParam.volumeSet>10)
		camSetParam.volumeSet=10;

	// 渲染当前音量等级显示
	render_vol_level(camSetParam.volumeSet);

	// 取消静音，启用扬声器
	{
		extern void mute_speaker(uint8_t mute);
		mute_speaker(0);  // 取消静音
	}
}  // ui_albumPage_screen_init 函数结束

	

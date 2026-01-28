/**
 * @file fly_demo.c
 * @brief Fly GUI演示程序 - 主实现文件
 * @details 提供相机界面的完整实现，包括主页、对讲、拍照、相册、设置等功能页面
 */

/*********************
 *      INCLUDES
 *********************/
// 系统配置
// 系统配置
#include "sys_config.h"
// 类型定义
#include "typesdef.h"
// CSI接口（摄像头传感器接口）
#include "lib/video/dvp/cmos_sensor/csi.h"
// 设备管理
#include "dev.h"
#include "devid.h"
// 硬件抽象层 - GPIO、LCD控制器、SPI
#include "hal/gpio.h"
#include "hal/lcdc.h"
#include "hal/spi.h"
// 操作系统抽象层 - 中断、字符串、信号量、互斥锁
#include "osal/irq.h"
#include "osal/string.h"
#include "osal/semaphore.h"
#include "osal/mutex.h"
// 标准C库
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// 视频处理设备 - VPP（视频后处理）、Scale（缩放）、JPG（JPEG编解码）
#include "dev/vpp/hgvpp.h"
#include "dev/scale/hgscale.h"
#include "dev/jpg/hgjpg.h"
#include "dev/lcdc/hglcdc.h"
#include "dev/csi/hgdvp.h"
// LCD和GUI库
#include "lib/lcd/lcd.h"
#include "lib/lcd/gui.h"
// 视频应用相关
#include "lib/video/dvp/jpeg/jpg.h"
#include "video_app/video_app.h"
#include "lib/vef/video_ef.h"
// LVGL GUI库
#include "lv_demo_widgets.h"
// AVI视频编解码
#include "openDML.h"
#include "avidemux.h"
#include "avi/play_avi.h"
// 回放功能
#include "playback/playback.h"
// UI语言、按键扫描、时钟应用、电池管理
#include "ui_language.h"
#include "keyScan.h"
#include "clock_app.h"
#include "battery.h"
// SPI Flash和系统配置
#include "hal/spi_nor.h"
#include "device.h"
#include "lib/syscfg/syscfg.h"
#include "syscfg.h"
// VPP IPF源
#include "vpp_ipf_src.h"
// 本地头文件
#include "fly_demo.h"
// FatFS文件系统
#include "ff.h"
// CSI内核
#include <csi_kernel.h>
// 婴儿监视器协议
// 婴儿监视器协议
#include "babyprotocol.h"

/**
 * @brief 用户配置信息结构体
 * @details 用于存储SPI Flash中的用户配置参数
 */
typedef struct
{
	struct spi_nor_flash *flash;  // SPI Flash设备指针
	uint32_t addr;                // 配置存储地址
	uint32_t size;                // 配置数据大小
} user_cfg_info;

// 全局用户配置信息实例
user_cfg_info flycfg_info;



// ============================================================================
// 宏定义和条件编译
// ============================================================================

#ifdef FLY_DEMO_4KEY_VERSION
#define VEDIO_LAYER_ROTATE	LCD_ROTATE_270
#elif LCD_VERTICAL
	#if  LCD_VIDEO_ROTATE_EN
	#define VEDIO_LAYER_ROTATE	LCD_ROTATE_90//LCD_ROTATE_90  //LCD_ROTATE_270
	#else
	#define VEDIO_LAYER_ROTATE	LCD_ROTATE_0//LCD_ROTATE_90  //LCD_ROTATE_270
	#endif
#else
#define VEDIO_LAYER_ROTATE	LCD_ROTATE_0//LCD_ROTATE_90  //LCD_ROTATE_270
#endif

// ============================================================================
// 全局变量定义
// ============================================================================

// 相机全局变量和设置参数
camera_global_t camera_gvar;   // 相机全局状态变量
cam_set_t camSetParam;         // 相机设置参数

// Flash 照片计数器（文件作用域静态变量）
static int flash_photo_count = 0;

// 用户自定义按键事件ID
uint32_t USER_KEY_EVENT = 0;

// 子页面视图标志
uint8_t settSub_view=0;  // 设置子页面视图标志
uint8_t gameSub_view=0;  // 游戏子页面视图标志

// ============================================================================
// 函数声明
// ============================================================================

// 设置子菜单显示/隐藏控制函数
void visible_setting_submenu0(void);
void invisible_setting_submenu0(void);
void back_settMenu(void);


// ============================================================================
// LVGL输入设备组管理
// ============================================================================

// 当前活动的输入组
lv_group_t * group_cur =NULL;
// 各页面的输入设备组
lv_group_t * home_group;     // 主页输入组
lv_group_t * rec_group;      // 录像页输入组
lv_group_t * camera_group;   // 拍照页输入组
lv_group_t * setting_group;  // 设置页输入组
lv_group_t * music_group;    // 音乐页输入组
lv_group_t * album_group;    // 相册页输入组
lv_group_t * game_group;     // 游戏页输入组

// 当前页面对象指针
lv_obj_t * curPage_obj;

// ============================================================================
// 各页面对象定义
// ============================================================================

/* USB页面对象 */
lv_obj_t * ui_usbPage;    // USB连接页面

/* 开机页面对象 */
lv_obj_t *ui_bootPage;

/* 开机欢迎页面对象 */
lv_obj_t * ui_poweronPage;

/* 关机页面对象 */
lv_obj_t * ui_poweroffPage;

/* 主页面对象 */
lv_obj_t * ui_homePage;          // 主页面容器
lv_obj_t * recPage_btn;          // 录像页按钮
lv_obj_t * intercomPage_btn;     // 对讲页按钮
lv_obj_t * cameraPage_btn;       // 拍照页按钮
lv_obj_t * settPage_btn;         // 设置页按钮
lv_obj_t * albumPage_btn;        // 相册页按钮
lv_obj_t * albumPage_9_flash_btn;  // 九宫格相册按钮
lv_obj_t * gamePage_btn;         // 游戏页按钮
lv_obj_t * musicPage_btn;        // 音乐页按钮
lv_obj_t * label_rec;            // 录像标签
USR_PAGE_BTN user_pagebtn_list[6];  // 主页按钮列表

// 主页面WiFi信号和电量控件
lv_obj_t *ui_homeTopBar;              // 主页顶部栏
lv_obj_t *ui_homeBatImg;              // 主页电池图标
lv_obj_t *ui_homeSignalPanel;         // 主页WiFi信号面板
lv_obj_t *ui_homeSignalLevels[4];     // 主页WiFi信号等级显示（4格）
lv_obj_t *ui_hTimeIconLabel;          // 主页时间标签

/* 视频页面对象（当前未使用）*/
lv_obj_t *ui_videoPage;
lv_obj_t *ui_videoTopBar;
lv_obj_t *ui_videoIconImg;
lv_obj_t *ui_vsdIconImg;
lv_obj_t *ui_vSdStaLabel;
lv_obj_t *ui_vfilmIconImg;
lv_obj_t *ui_vFilmQualityLabel;
lv_obj_t *ui_vBatImg;
lv_obj_t *ui_videoBtmBar;
lv_obj_t *ui_vTimeIconLabel;
lv_obj_t *ui_RecTimeIconLabel;

/* 魔法音效信息标签 */
lv_obj_t *ui_voiceinfo_lable;

/* 对讲页面对象 */
lv_obj_t *ui_intercomPage;       // 对讲页面容器
lv_obj_t *ui_intercomTopBar;     // 对讲页顶部栏
lv_obj_t *ui_intercomBtmBar;     // 对讲页底部栏
lv_obj_t *ui_isdIconImg;         // 对讲页SD卡图标
lv_obj_t *ui_iSdStaLabel;        // 对讲页SD卡状态标签
lv_obj_t *ui_intercomIconImg;    // 对讲页图标
lv_obj_t *ui_iBatIconLabel;      // 对讲页电池图标标签
lv_obj_t *ui_intercomBatImg;     // 对讲页电池图片

/* 拍照页面对象 */
lv_obj_t *ui_cameraPage;         // 拍照页面容器
lv_obj_t *ui_camTopBar;          // 拍照页顶部栏
lv_obj_t *ui_csdIconImg;         // 拍照页SD卡图标
lv_obj_t *ui_cSdStaLabel;        // 拍照页SD卡状态标签
lv_obj_t *ui_camIconImg;         // 拍照页图标
lv_obj_t *ui_cBatIconLabel;      // 拍照页电池图标标签
lv_obj_t *ui_camBatImg;          // 拍照页电池图片
lv_obj_t *ui_camPrinterFlag;     // 拍照页打印标志
lv_obj_t *ui_camBtmBar;          // 拍照页底部栏
lv_obj_t *ui_DvIconImg;          // DV图标（用于拍摄动画）
lv_obj_t *ui_cTimeIconLabel;     // 拍照页时间图标标签
lv_obj_t *ui_photoQualityLabel;  // 拍照页画质标签
lv_obj_t *ui_focusBtn;           // 对焦按钮
lv_obj_t *ui_focusImg;           // 对焦图片（拍摄动画用）

/* 设置页面对象 */
#if 1
lv_obj_t *ui_settingPage;        // 设置页面容器
lv_obj_t *ui_settNextBtn;        // 设置页下一页按钮
lv_obj_t *ui_settPrevBtn;        // 设置页上一页按钮
lv_obj_t *ui_settTabView;        // 设置页标签视图
lv_obj_t *ui_settTopBar;         // 设置页顶部栏
#endif

/* 游戏页面对象（当前未使用）*/
#if 0
lv_obj_t *ui_settBatImg;        // 设置页电池图片
lv_obj_t *ui_sTimeIconLabel;    // 设置页时间图标标签

lv_obj_t *ui_gamePage;          // 游戏页面容器
lv_obj_t *ui_gameTopBar;        // 游戏页顶部栏
lv_obj_t *ui_gameTabView;       // 游戏页标签视图
lv_obj_t *ui_gamePrevBtn;       // 游戏页上一页按钮
lv_obj_t *ui_gameNextBtn;       // 游戏页下一页按钮
lv_obj_t *ui_gameBatImg;        // 游戏页电池图片
lv_obj_t *ui_game_opview;       // 游戏页操作视图
#endif

/* 相册页面对象 */
lv_obj_t *ui_albumPage;         // 相册页面容器
lv_obj_t *ui_albumTopBar;       // 相册页顶部栏
lv_obj_t *ui_aSdIconImg;        // 相册页SD卡图标
lv_obj_t *ui_aSdStaLabel;       // 相册页SD卡状态标签
lv_obj_t *ui_albumPrinterFlag;  // 相册页打印标志
lv_obj_t *ui_albumBatImg;       // 相册页电池图片
lv_obj_t *ui_albumIconImg;      // 相册页图标
lv_obj_t *ui_fileQualityLabel;  // 文件质量标签
lv_obj_t *ui_albumBtmBar;       // 相册页底部栏
lv_obj_t *ui_fileFormatLabel;   // 文件格式标签
lv_obj_t *ui_fileNumsLabel;     // 文件数量标签
lv_obj_t *ui_albumPrevBtn;      // 相册页上一张按钮
lv_obj_t *ui_albumNextBtn;      // 相册页下一张按钮

/* 九宫格相关对象 */
lv_obj_t *ui_albumGridContainer = NULL;      // 九宫格容器
lv_obj_t *ui_albumGridItems[9] = {NULL};     // 九宫格项目数组
lv_obj_t *ui_albumPreviewPanel = NULL;       // 大图预览面板
lv_obj_t *album_9_Panel = NULL;              // 九宫格面板容器（用于 ui_album_9_Page.c）
uint8_t album_view_mode = 0;                 // 0=九宫格模式, 1=大图预览模式
uint8_t album_grid_start_index = 0;          // 当前九宫格起始索引
uint8_t album_grid_focused_index = 0;        // 九宫格当前焦点索引

/* 音乐页面对象（当前未使用）*/
#if 0
lv_obj_t *ui_musicPage;         // 音乐页面容器
lv_obj_t *ui_musicTopBar;       // 音乐页顶部栏
lv_obj_t *ui_musicIconImg;      // 音乐页图标
lv_obj_t *ui_msdIconImg;        // 音乐页SD卡图标
lv_obj_t *ui_musicBatImg;       // 音乐页电池图片
lv_obj_t *ui_musiBtmBar;        // 音乐页底部栏
lv_obj_t *ui_playPauseIcon;     // 播放/暂停图标
lv_obj_t *ui_playTimeLabel;     // 播放时间标签
lv_obj_t *ui_playTimeIndex;     // 播放时间索引
lv_obj_t *ui_songNumLabel;      // 歌曲编号标签
lv_obj_t *ui_musiclist;         // 音乐列表
lv_obj_t *ui_musicbtn0;         // 音乐按钮0
lv_obj_t *ui_musicbtn1;         // 音乐按钮1
#endif

/* 通用对话框面板 */
lv_obj_t * ui_dialogPanel;      // 对话框面板容器
lv_obj_t * ui_dialogContent;    // 对话框内容

/* 音量控制面板 */
lv_obj_t * ui_volPanel;         // 音量面板容器
lv_obj_t * ui_lisglabel;        // 音量图标标签
lv_obj_t *ui_volumeLevels[10];  // 音量等级显示（10格）

/* 麦克风图标 */
lv_obj_t * mic_img;             // 麦克风图片

/* WiFi信号显示面板 */
lv_obj_t *ui_signalPanel;       // WiFi信号面板容器
lv_obj_t *ui_signalLevels[4];   // WiFi信号等级显示（4格）

/* WiFi配对面板 */
lv_obj_t * ui_pairPanel;        // 配对面板容器
lv_obj_t * ui_pairTeimlabel;    // 配对时间标签

/* 调试信息显示对象（仅调试模式）*/
lv_obj_t * ui_speedinfo_rx_obj; // 接收速度显示对象
lv_obj_t * ui_speedinfo_tx_obj; // 发送速度显示对象
lv_obj_t * ui_speedinfo_id_obj; // 设备ID显示对象
lv_obj_t * ui_speedinfo_num_obj;// 其他信息显示对象

// ============================================================================
// 外部变量声明
// ============================================================================

extern uint16_t rx_speed,tx_speed;  // WiFi接收/发送速度
extern uint8_t dispnum;             // 显示设备数量

#ifdef DISPLAY_DEBUGINFO_ENABLE
// 调试信息显示缓冲区
char msgtx_str[20];      // 发送速度字符串
char msgrx_str[20];      // 接收速度字符串
char msgid_str[40];      // 设备ID字符串
char msgnum_str[100];    // 其他信息字符串

// WiFi信号相关函数
extern int8 bbm_rx_rssi_get(void);        // 获取RSSI信号强度
extern int8 bbm_rx_evm_get(void);         // 获取EVM误差矢量幅度
extern uint16 bbm_rx_freq_get(void);      // 获取频率
extern int32 bbm_rx_freq_offset_get(void);// 获取频率偏移

extern uint8_t mcs_send;     // MCS调制编码方案
#endif

// 字符串缓冲区
char pair_str[100];          // 配对信息字符串
char magicVoice_str[20];     // 魔法音效字符串

// 外部设备状态变量
extern Vpp_stream photo_msg;       // VPP照片流信息
extern lcd_msg lcd_info;           // LCD消息信息
extern volatile vf_cblk g_vf_cblk; // 视频帧控制块
extern gui_msg gui_cfg;            // GUI配置信息
extern volatile uint8_t bbm_displaydecode_run; // 显示解码运行标志

// ============================================================================
// 全局状态变量
// ============================================================================

volatile uint8  printer_action = 0;  // 打印动作标志
uint8_t uvc_start = 0;              // USB视频设备启动标志
uint8_t rec_open;                   // 录像打开标志
uint8_t enlarge_glo = 10;           // 放大倍数
uint8_t rahmen_open;                // 相框打开标志
uint8_t name_rec_photo[32];         // 照片文件名缓冲区

// 录像时间结构体
struct lv_time rec_time;

// IPF（图像处理框架）更新标志
volatile uint8_t ipf_update_flag =0;  // IPF更新标志
uint8_t ipf_index_num=0;              // IPF索引号

// ============================================================================
// 设置列表相关函数声明
// ============================================================================

void format_list();           // 格式化列表
void language_list();         // 语言列表
void sound_list();            // 声音列表
void ios_list();              // iOS列表
void recres_list();           // 录像分辨率列表
void game_list();             // 游戏列表
void camres_list();           // 摄像头分辨率列表
void cycle_list();            // 循环列表
void continous_shot_list();   // 连拍列表

// 录像相关函数
uint32_t file_mode (const char *mode);                    // 获取文件模式
void start_record_thread(uint8_t video_fps,uint8_t audio_frq); // 启动录像线程
uint8_t send_stop_record_cmd();                           // 发送停止录像命令

uint8_t  lcd_pair_success;  // LCD配对成功标志

// ============================================================================
// UI图片资源数组
// ============================================================================

// 电池图标数组（3个等级：低电量、中电量、满电量）
const lv_img_dsc_t *ui_imgset_iconBat[3] = {&iconBat0,&iconBat1,&iconBat2};

// 对焦图标数组（正常/按下）
const lv_img_dsc_t *ui_imgset_iconFocus[2] = {&iconFocus,&iconFocusP};
// 下一页图标数组（正常/按下）
const lv_img_dsc_t *ui_imgset_iconNext[2] = {&iconNext,&iconNextP};
// 上一页图标数组（正常/按下）
const lv_img_dsc_t *ui_imgset_iconPrev[2] = {&iconPrev,&iconPrevP};
// 主页对讲图标数组（正常/高亮）
const lv_img_dsc_t *ui_imgset_iconHomeintercom[2] = {&iconHomeIntercom0,&iconHomeIntercom1};
// 主页拍照图标数组（正常/高亮）
const lv_img_dsc_t *ui_imgset_iconHomeCamera[2] = {&iconHomeCamera0,&iconHomeCamera1};
// 主页菜单图标数组（正常/高亮）
const lv_img_dsc_t *ui_imgset_iconHomeMenu[2] = {&iconHomeMenu0,&iconHomeMenu1};
// 主页播放图标数组（正常/高亮）
const lv_img_dsc_t *ui_imgset_iconHomePlayer[2] = {&iconHomePlayer0,&iconHomePlayer1};

// ============================================================================
// PSRAM内存缓冲区
// ============================================================================

// VGA图像缓冲区（双缓冲，用于YUV422格式）
// 640*480是Y分量，640*480/2是UV分量
uint8_t vga_room[2][640*480+640*480/2]__attribute__ ((aligned(4),section(".psram.src")));

// JPEG编解码缓冲区（50KB）
uint8_t jpg_psram_mem[50*1024] __attribute__ ((aligned(4),section(".psram.src")));

// ============================================================================
// 时间处理函数
// ============================================================================

/**
 * @brief 重置时间结构体
 * @param time_now 时间结构体指针
 */
void lv_time_reset(struct lv_time *time_now){
	time_now->lv_hour = 0;
	time_now->lv_min  = 0;
	time_now->lv_sec  = 0;
}

/**
 * @brief 时间加1秒
 * @param time_now 时间结构体指针
 * @details 自动处理分、时的进位，最大支持99小时
 */
void lv_time_add(struct lv_time *time_now){
	if(time_now->lv_sec == 59){
		if(time_now->lv_min == 59){
			if(time_now->lv_hour >= 99){
				// 超过99小时，重置为0
				time_now->lv_hour = 0;
				time_now->lv_min  = 0;
				time_now->lv_sec  = 0;
			}else{
				// 小时加1
				time_now->lv_hour++;
				time_now->lv_min  = 0;
				time_now->lv_sec  = 0;
			}
		}else{
			// 分钟加1
			time_now->lv_min++;
			time_now->lv_sec = 0;
		}
	}else{
		// 秒加1
		time_now->lv_sec++;
	}
}

/**
 * @brief 显示时间到标签
 * @param p_label 标签对象指针
 * @param time_now 时间结构体指针
 * @param recolor_val 颜色值字符串（NULL表示不使用颜色）
 */
void lv_time_display(lv_obj_t * p_label,struct lv_time *time_now,char *recolor_val){
	static char time_str[20];
	printf("%02d:%02d:%02d\r\n",time_now->lv_hour,time_now->lv_min,time_now->lv_sec);

	if(recolor_val)
		sprintf(time_str,"%s %02d:%02d:%02d#",recolor_val,time_now->lv_hour,time_now->lv_min,time_now->lv_sec);
	else
		sprintf(time_str,"%02d:%02d:%02d",time_now->lv_hour,time_now->lv_min,time_now->lv_sec);

	lv_label_set_text(p_label,time_str);
}

/**
 * @brief 显示完整日期时间到标签
 * @param p_label 标签对象指针
 * @param rtc RTC时钟结构体指针
 * @param recolor_val 颜色值字符串（NULL表示不使用颜色）
 */
void lv_clock_display(lv_obj_t * p_label, user_clock_t *rtc,char *recolor_val){
	static char time_str[24];

	if(recolor_val)
		sprintf(time_str,"%s %04d/%02d/%02d %02d:%02d:%02d#",recolor_val,rtc->year,rtc->month,rtc->day,rtc->hour,rtc->minute,rtc->second);
	else
		sprintf(time_str,"%04d/%02d/%02d %02d:%02d:%02d",rtc->year,rtc->month,rtc->day,rtc->hour,rtc->minute,rtc->second);

	lv_label_set_text(p_label,time_str);
}

// ============================================================================
// DV闪光灯控制函数
// ============================================================================

#if 1

/**
 * @brief 控制DV闪光灯图标显示/隐藏
 * @param flag 1-显示, 0-隐藏
 */
void dv_flash_onoff(uint8_t flag)
{
	if(flag)
		lv_obj_clear_flag(ui_DvIconImg, LV_OBJ_FLAG_HIDDEN);   /// 显示
	else
		lv_obj_add_flag(ui_DvIconImg, LV_OBJ_FLAG_HIDDEN);      /// 隐藏
}

/**
 * @brief 设置DV闪光灯图标（录制状态闪烁）
 * @param flash 1-白灯（录制中）, 0-红灯（待机）
 */
void rec_dv_flash(uint8_t flash){

	if(flash == 1)
		lv_img_set_src(ui_DvIconImg,&iconDv_w);  // 白色：录制中
	else
		lv_img_set_src(ui_DvIconImg,&iconDv_r);  // 红色：待机
}
#endif


// ============================================================================
// 外部缓冲区引用
// ============================================================================

extern uint8_t osd_menu565_buf[SCALE_HIGH*SCALE_WIDTH*2];  // OSD菜单RGB565缓冲区

// ============================================================================
// 页面事件处理函数
// ============================================================================

/**
 * @brief 关机页面事件处理
 * @param e 事件结构体指针
 * @details 处理关机页面的按键事件，支持写入RGB测试文件
 */
void ui_event_poweroffPage(lv_event_t * e){

    lv_event_code_t event_code = lv_event_get_code(e);
    lv_obj_t * target = lv_event_get_target(e);
 	uint32_t* key_val = (uint32_t*)e->param;
	static file_write_cnt =8;  // 文件写入计数器（测试用）
	char name[128];
    void *rgb_fd = NULL;

	if(event_code==USER_KEY_EVENT)
    {
		switch(*key_val)
		{
			case AD_UP:     // 上键
			break;

			case AD_DOWN:   // 下键
			break;

			case AD_PRESS:  // 确认键
			if((file_write_cnt)&&(camera_gvar.page_cur==PAGE_POWEROFF))
			{
				// 写入RGB测试文件（调试用）
				sprintf(name, "0:%d.rgb", file_write_cnt);
				rgb_fd = osal_fopen(name, "wb+");
				if (rgb_fd) {
					osal_fwrite(osd_menu565_buf,1,(SCALE_HIGH*SCALE_WIDTH*2),rgb_fd);
					osal_fclose(rgb_fd);
					os_printf("## finsish rgb write\n ");
				}
				file_write_cnt--;
			}
            break;

			default:
			break;
		}
	}
}

/**
 * @brief 通用事件处理函数
 * @param e 事件结构体指针
 * @details 根据当前页面分发事件到对应的页面处理函数
 */
void event_handler(lv_event_t * e)
{
	lv_event_code_t code = lv_event_get_code(e);
	struct lcdc_device *lcd_dev;
	struct scale_device *scale_dev;
	scale_dev = (struct scale_device *)dev_get(HG_SCALE1_DEVID);
	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);

	// printf("## event_handler=%d \n",code);

	if((code == LV_EVENT_CLICKED) ||(code==USER_KEY_EVENT))
	{
		LV_LOG_USER("Clicked");

		printf(" # Clicked camera_gvar.page_cur=%d ,event_handler=%d USER_KEY_EVENT=%d  \n",camera_gvar.page_cur,code,USER_KEY_EVENT);

		// 根据当前页面分发事件
		if(camera_gvar.page_cur == PAGE_HOME){
			ui_event_homePage(e);
		}
		else if(camera_gvar.page_cur == PAGE_INTERCOM){
			ui_event_intercomPage(e);
		}
		else if(camera_gvar.page_cur == PAGE_CAMERA){
			ui_event_cameraPage(e);
		}
		else if(camera_gvar.page_cur == PAGE_ALBUM){
			ui_event_albumPage(e);
		}
#if 0
		// 以下页面当前未使用
		else if(camera_gvar.page_cur == PAGE_VIDEO){
			ui_event_recPage(e);
		}
		else if(camera_gvar.page_cur == PAGE_SET){
			ui_event_settPage(e);
		}
		else if(camera_gvar.page_cur == PAGE_GAME){
			ui_event_gamePage(e);
		}
		else if(camera_gvar.page_cur == PAGE_MUSIC){
			ui_event_musicPage(e);
		}
#endif
		else if(camera_gvar.page_cur == PAGE_POWEROFF){
			ui_event_poweroffPage(e);
		}else if (camera_gvar.page_cur == PAGE_SETTING)
		{
			ui_event_settingPage(e);
		}

	}
	else if(code == LV_EVENT_VALUE_CHANGED) {
		LV_LOG_USER("Toggled");
	}
}

// ============================================================================
// 状态处理函数
// ============================================================================

/**
 * @brief 电池状态处理函数
 * @details 根据当前页面更新电池图标显示
 */
void batteryStatusProcess(void)
{
	uint8_t bt_status=get_batlevel();  // 获取电池等级（0-4）

	// 边界保护：确保索引不超过数组大小（只有3个图标：0,1,2）
	if(bt_status > 2) {
		bt_status = 2;  // 超过2的都映射到满电量图标
	}

	// 根据当前页面更新对应的电池图标
	if(camera_gvar.page_cur == PAGE_INTERCOM)  // 对讲页面
		{lv_img_set_src(ui_intercomBatImg, ui_imgset_iconBat[bt_status]);
		os_printf("ui_imgset_iconBat!!!!\r\n");}
	else if(camera_gvar.page_cur == PAGE_CAMERA)  // 拍照页面
		{lv_img_set_src(ui_camBatImg, ui_imgset_iconBat[bt_status]);
		os_printf("ui_imgset_iconBat!!!!\r\n");}
	else if(camera_gvar.page_cur == PAGE_ALBUM)  // 相册页面
		{lv_img_set_src(ui_albumBatImg, ui_imgset_iconBat[bt_status]);
		os_printf("ui_imgset_iconBat!!!!\r\n");}
	// else if(camera_gvar.page_cur == PAGE_VIDEO)  // 录像页面（未使用）
	// 	lv_img_set_src(ui_vBatImg, ui_imgset_iconBat[bt_status]);
	// else if(camera_gvar.page_cur == PAGE_SET)  // 设置页面（未使用）
	// 	lv_img_set_src(ui_settBatImg, ui_imgset_iconBat[bt_status]);
	// else if(camera_gvar.page_cur == PAGE_GAME)  // 游戏页面（未使用）
	// 	lv_img_set_src(ui_gameBatImg, ui_imgset_iconBat[bt_status]);
	// else if(camera_gvar.page_cur == PAGE_MUSIC)  // 音乐页面（未使用）
	// 	lv_img_set_src(ui_musicBatImg, ui_imgset_iconBat[bt_status]);
}

/**
 * @brief 获取电池图标（带边界保护）
 * @return 电池图标指针
 * @details 自动处理边界情况，确保数组访问安全
 */
const lv_img_dsc_t *get_battery_icon(void)
{
	uint8_t level = get_batlevel();

	// 边界保护：只有3个图标（索引0-2）
	if(level > 2) {
		level = 2;  // 超过2的都映射到满电量图标
	}

	return ui_imgset_iconBat[level];
}

/**
 * @brief 状态过滤函数（防止状态抖动）
 * @param status 当前读取的状态值
 * @return 过滤后的稳定状态值
 * @details 需要连续4次读取到相同状态才更新返回值，防止SD卡插拔时的状态抖动
 */
static uint8_t status_filter(uint8_t status)
{
    static uint8_t used_status = 3;  // 使用的稳定状态（3=无卡）
    static uint8_t old_status;       // 上次读取的状态
    static uint8_t sta_counter;      // 状态计数器

    if (old_status != status) {
        // 状态变化，重置计数器
        sta_counter = 0;
        old_status = status;
    } else {
        // 状态连续相同，增加计数器
        sta_counter++;
        if (sta_counter == 4) {
            // 连续4次相同，更新稳定状态
            used_status = status;
        }
    }
    return used_status;
}

/**
 * @brief SD卡状态处理函数
 * @details 根据SD卡插拔状态更新UI显示
 */
void sdcStatusProcess(void)
{
	uint8_t sd_status ;
	static uint8_t sd_backstatus =0;

	static uint8_t count=0;
	static uint8_t b_sta=0xff;

	sd_status = status_filter(get_sd_status());

	if(sd_status !=3)
	{
		camera_gvar.sd_online =1;
	}
	else
		camera_gvar.sd_online =0;

	// if(camera_gvar.sd_online==b_sta)
	// {
	// 	return ;
	// }
	b_sta =camera_gvar.sd_online;

	if(b_sta) // visiable
	{

		if(camera_gvar.page_cur == PAGE_INTERCOM)//photo
			lv_obj_clear_flag( ui_isdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		else if(camera_gvar.page_cur == PAGE_CAMERA)//photo
			lv_obj_clear_flag( ui_csdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		else if(camera_gvar.page_cur == PAGE_ALBUM)//playback
			lv_obj_clear_flag( ui_aSdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		// else if(camera_gvar.page_cur == PAGE_VIDEO)//rec
		// 	lv_obj_clear_flag( ui_vsdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		// else if(camera_gvar.page_cur == PAGE_MUSIC)//music
		// 	lv_obj_clear_flag( ui_msdIconImg, LV_OBJ_FLAG_HIDDEN );    /// Flags
		//else if(camera_gvar.page_cur == PAGE_SET)//sett
		//lv_obj_clear_flag(ui_settBatImg, ui_imgset_iconBat[bt_status]);
		//else if(camera_gvar.page_cur == PAGE_GAME)//game
		//lv_obj_clear_flag(ui_gameBatImg, ui_imgset_iconBat[bt_status]);

	}
	else  //invisiable
	{
		
		if(camera_gvar.page_cur == PAGE_INTERCOM)//photo
			lv_obj_add_flag( ui_isdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		else if(camera_gvar.page_cur == PAGE_CAMERA)//photo
			lv_obj_add_flag( ui_csdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		else if(camera_gvar.page_cur == PAGE_ALBUM)//playback
			lv_obj_add_flag( ui_aSdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		// else if(camera_gvar.page_cur == PAGE_VIDEO)//rec
		// 	lv_obj_add_flag( ui_vsdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
		// else if(camera_gvar.page_cur == PAGE_MUSIC)//music
		// 	lv_obj_add_flag( ui_msdIconImg, LV_OBJ_FLAG_HIDDEN );    /// Flags
		//else if(camera_gvar.page_cur == PAGE_SET)//sett
		//lv_obj_clear_flag(ui_settBatImg, ui_imgset_iconBat[bt_status]);
		//else if(camera_gvar.page_cur == PAGE_GAME)//game
		//lv_obj_clear_flag(ui_gameBatImg, ui_imgset_iconBat[bt_status]);

	}

}

/**
 * @brief 主页面图标闪烁效果
 * @details 实现主页按钮的闪烁效果，每700ms闪烁一次
 */
void homePageIconFlash(void)
{
	static uint8_t flash =0;          // 闪烁状态标志
	static uint8_t count_down =7;     // 倒计时计数器（700ms）
	uint8_t i =0;
	lv_obj_t *btn = NULL;

	if(camera_gvar.page_cur == PAGE_HOME){  // 仅在主页执行闪烁效果
		if(camera_gvar.immediately_reflash_flag)
		{
			// 立即刷新标志，强制立即闪烁
			count_down=0;
			flash =0;
			camera_gvar.immediately_reflash_flag=0;
		}

		if(count_down)
			count_down--;


		if(count_down==0)
		{
			count_down=7;

			if(home_group != NULL){
				//btn = lv_group_get_focused(home_group);
				//btn = ui_pagebtn_list[camera_gvar.pagebtn_index];
				flash ^=1;
				if(flash)
				{
					for(i=0;i<4;i++)
					{
						if(camera_gvar.pagebtn_index ==i)
							lv_obj_set_style_bg_img_src(user_pagebtn_list[i].pagebtn, user_pagebtn_list[i].bimg, LV_PART_MAIN | LV_STATE_DEFAULT );
						else
							lv_obj_set_style_bg_img_src(user_pagebtn_list[i].pagebtn, user_pagebtn_list[i].nimg, LV_PART_MAIN | LV_STATE_DEFAULT );
					}

				}
				else
				{
					for(i=0;i<4;i++)
					{
						lv_obj_set_style_bg_img_src(user_pagebtn_list[i].pagebtn, user_pagebtn_list[i].nimg, LV_PART_MAIN | LV_STATE_DEFAULT );
					}
				}
			}
		}
	}
}

// 设置页面列表项刷新函数
void settingPageFlash(void)
{
	uint8_t i = 0;
	static uint8_t last_index = 0xFF;  // 记录上次选中的索引，0xFF表示无效值

	if(camera_gvar.page_cur == PAGE_SETTING){  // 只在设置页面刷新
		if(camera_gvar.immediately_reflash_flag || last_index != camera_gvar.setting_list_index)
		{
			camera_gvar.immediately_reflash_flag = 0;

			// 更新所有列表项的焦点状态
			for(i = 0; i < 5; i++)
			{
				if(setting_items[i] != NULL)
				{
					if(camera_gvar.setting_list_index == i)
					{
						// 选中项：显示黄色边框和背景
						lv_obj_add_state(setting_items[i], LV_STATE_FOCUSED);
					}
					else
					{
						// 非选中项：移除焦点状态
						lv_obj_clear_state(setting_items[i], LV_STATE_FOCUSED);
					}
				}
			}

			last_index = camera_gvar.setting_list_index;
		}
	}
}

#if 0

void dvp_vpp_reset()
{
	uint32 mj1_on,mj0_on;
	struct jpg_device *jpeg0_dev,*jpeg1_dev;	
	jpeg0_dev = (struct jpg_device *)dev_get(HG_JPG0_DEVID);		
	dvp_close(dvp_test);
	vpp_close(vpp_test);
	mj0_on = jpg_is_online(jpeg0_dev);
	if(mj0_on)
		jpg_close(jpeg0_dev);
	jpeg1_dev = (struct jpg_device *)dev_get(HG_JPG1_DEVID);		
	mj1_on = jpg_is_online(jpeg1_dev);
	if(mj1_on)
		jpg_close(jpeg1_dev);

	
	os_printf("fv\r\n");
	if(mj1_on)
		jpg_open(jpeg1_dev);
	if(mj0_on)
		jpg_open(jpeg0_dev);	
	vpp_open(vpp_test);
	dvp_open(dvp_test);

}
#endif

/**
 * @brief 启动拍照动画
 * @details 显示对焦图标，并设置动画时长为800ms
 */
void takePhotoAnimationStart(void)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA))  // 仅在对讲或拍照页面执行
	{
		// 显示对焦图标
		if(camera_gvar.page_cur==PAGE_INTERCOM)
			bbm_displaydecode_run =0;  // 暂停视频解码显示

		lv_obj_clear_flag( ui_focusImg, LV_OBJ_FLAG_HIDDEN );   /// 显示对焦图标
		camera_gvar.shot_anim_times =8;  // 设置动画时长（8 * 100ms = 800ms）
	}
}

/**
 * @brief 处理拍照动画过程
 * @param devs VPP设备指针
 * @details 分两个阶段：1. 关闭JPG和VPP设备（600ms时） 2. 重新打开设备（800ms时）
 */
void takePhotoAnimationProcess(struct vpp_device * devs)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA))  //camera page
	{
		if(camera_gvar.shot_anim_times)
		{
			camera_gvar.shot_anim_times --;
			if(camera_gvar.shot_anim_times== 6)
			{
				// ==  2
				//change img
				lv_img_set_src(ui_focusImg, ui_imgset_iconFocus[1]);
				
				#if 1
				{
					struct jpg_device * jpeg0_dev = (struct jpg_device *)dev_get(HG_JPG0_DEVID);		
					jpg_close(jpeg0_dev);
					vpp_close(devs);

				}
				
				
				#endif
			}
			else if(camera_gvar.shot_anim_times ==0)
			{
				// ==10
				//invisiable shot icon
				lv_obj_add_flag( ui_focusImg, LV_OBJ_FLAG_HIDDEN );   /// Flags
				lv_img_set_src(ui_focusImg, ui_imgset_iconFocus[0]);
				// test
				
				#if 1
				{
					struct jpg_device * jpeg0_dev = (struct jpg_device *)dev_get(HG_JPG0_DEVID);
					jpg_open(jpeg0_dev);
					vpp_open(devs);
				}
				#endif

				if(camera_gvar.page_cur==PAGE_INTERCOM)
					bbm_displaydecode_run =1;
			}
		}
	}
}

/**
 * @brief 启动"下一张"按钮按下动画
 * @details 显示按下的图标状态，持续200ms
 */
void nextp_AnimationStart(void)
{
	if(camera_gvar.nextp_anim_times==0)
	{
		if(camera_gvar.page_cur==PAGE_ALBUM)  // 相册页面
		{
			lv_obj_set_style_bg_img_src( ui_albumNextBtn, ui_imgset_iconNext[1], LV_PART_MAIN | LV_STATE_DEFAULT );
			camera_gvar.nextp_anim_times =2;  // 200ms动画时长
		}
		// else if(camera_gvar.page_cur==PAGE_GAME)  // 游戏页面（未使用）
		// {
		// 	lv_obj_set_style_bg_img_src( ui_gameNextBtn, ui_imgset_iconNext[1], LV_PART_MAIN | LV_STATE_DEFAULT );
		// 	camera_gvar.nextp_anim_times =2;
		// }
		// else if(camera_gvar.page_cur==PAGE_SET)  // 设置页面（未使用）
		// {
		// 	lv_obj_set_style_bg_img_src( ui_settNextBtn, ui_imgset_iconNext[1], LV_PART_MAIN | LV_STATE_DEFAULT );
		// 	camera_gvar.nextp_anim_times =2;
		// }
	}
}

/**
 * @brief 启动"上一张"按钮按下动画
 * @details 显示按下的图标状态，持续200ms
 */
void prevp_AnimationStart(void)
{
	if(camera_gvar.prevp_anim_times ==0)
	{
		if(camera_gvar.page_cur==PAGE_ALBUM)  // 相册页面
		{
			lv_obj_set_style_bg_img_src( ui_albumPrevBtn, ui_imgset_iconPrev[1], LV_PART_MAIN | LV_STATE_DEFAULT );
			camera_gvar.prevp_anim_times =2;  // 200ms动画时长
		}
		// else if(camera_gvar.page_cur==PAGE_GAME)  // 游戏页面（未使用）
		// {
		// 	lv_obj_set_style_bg_img_src( ui_gamePrevBtn, ui_imgset_iconPrev[1], LV_PART_MAIN | LV_STATE_DEFAULT );
		// 	camera_gvar.prevp_anim_times =2;
		// }
		// else if(camera_gvar.page_cur==PAGE_SET)  // 设置页面（未使用）
		// {
		// 	lv_obj_set_style_bg_img_src( ui_settPrevBtn, ui_imgset_iconPrev[1], LV_PART_MAIN | LV_STATE_DEFAULT );
		// 	camera_gvar.prevp_anim_times =2;
		// }
	}
}

/**
 * @brief 处理上一张/下一张按钮的按下动画恢复
 * @details 200ms后将按钮图标恢复为正常状态
 */
void nextprev_PressAnimationProcess(void)
{
		if(camera_gvar.nextp_anim_times)
		{
			camera_gvar.nextp_anim_times --;
			if(camera_gvar.nextp_anim_times ==0)
			{
				if(camera_gvar.page_cur==PAGE_ALBUM) //camera page			
					lv_obj_set_style_bg_img_src( ui_albumNextBtn, ui_imgset_iconNext[0], LV_PART_MAIN | LV_STATE_DEFAULT );
				// else if(camera_gvar.page_cur==PAGE_GAME) //game page			
				// 	lv_obj_set_style_bg_img_src( ui_gameNextBtn, ui_imgset_iconNext[0], LV_PART_MAIN | LV_STATE_DEFAULT );
				// else if(camera_gvar.page_cur==PAGE_SET) //sett page			
				// 	lv_obj_set_style_bg_img_src( ui_settNextBtn, ui_imgset_iconNext[0], LV_PART_MAIN | LV_STATE_DEFAULT );
			}
		}

		if(camera_gvar.prevp_anim_times)
		{
			camera_gvar.prevp_anim_times --;
			if(camera_gvar.prevp_anim_times ==0)
			{
				if(camera_gvar.page_cur==PAGE_ALBUM) //camera page			
					lv_obj_set_style_bg_img_src( ui_albumPrevBtn, ui_imgset_iconPrev[0], LV_PART_MAIN | LV_STATE_DEFAULT );
				// if(camera_gvar.page_cur==PAGE_GAME) //game page			
				// 	lv_obj_set_style_bg_img_src( ui_gamePrevBtn, ui_imgset_iconPrev[0], LV_PART_MAIN | LV_STATE_DEFAULT );
				// if(camera_gvar.page_cur==PAGE_SET) //sett page			
				// 	lv_obj_set_style_bg_img_src( ui_settPrevBtn, ui_imgset_iconPrev[0], LV_PART_MAIN | LV_STATE_DEFAULT );
				
			}
		}
}

// ============================================================================
// 时间和WiFi相关函数
// ============================================================================

/**
 * @brief 日期时间显示
 * @details 在主页面、对讲和拍照页面显示当前日期时间
 */
void date_time_display(void)
{
	// if(camera_gvar.page_cur == PAGE_VIDEO)
	// 	lv_clock_display(ui_vTimeIconLabel,&sw_rtc,NULL);

	if(camera_gvar.page_cur == PAGE_HOME)  // 主页面
		lv_clock_display(ui_hTimeIconLabel,&sw_rtc,NULL);

	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA))  // 对讲或拍照页面
		lv_clock_display(ui_cTimeIconLabel,&sw_rtc,NULL);

	// if(camera_gvar.page_cur == PAGE_SET)
	// 	lv_clock_display(ui_sTimeIconLabel,&sw_rtc,NULL);
}

extern struct system_status sys_status;

/**
 * @brief 获取WiFi连接状态
 * @return 1-已连接, 0-未连接
 */
uint8_t get_wifi_connect_flag(void)
{
	return sys_status.wifi_connected;
}

/**
 * @brief WiFi连接状态处理
 * @details 根据WiFi连接状态调整对讲页面背景透明度
 */
void wifi_connect_process(void)
{
	if(camera_gvar.page_cur == PAGE_INTERCOM){
		if(get_wifi_connect_flag())
			lv_obj_set_style_bg_opa(ui_intercomPage, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 已连接：背景透明（显示视频）
		else
			lv_obj_set_style_bg_opa(ui_intercomPage, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 未连接：背景不透明
	}
}

// ============================================================================
// 调试信息显示
// ============================================================================

#ifdef DISPLAY_DEBUGINFO_ENABLE
/**
 * @brief 显示WiFi调试信息
 * @param rx_speed 接收速度
 * @param tx_speed 发送速度
 * @param lcd_num 显示设备数量
 * @param id 设备ID
 */
void display_msg(uint32 rx_speed,uint32 tx_speed,uint32 lcd_num,uint32 id){
	memset(msgtx_str,0,20);
	sprintf(msgtx_str,"rx:#ff0088 %02d#Kbyte",rx_speed);
	lv_label_set_text(ui_speedinfo_rx_obj,msgtx_str);
	memset(msgrx_str,0,20);
	sprintf(msgrx_str,"tx:#ff0088 %02d#Kbyte",tx_speed);
	lv_label_set_text(ui_speedinfo_tx_obj,msgrx_str);

	memset(msgid_str,0,40);
	sprintf(msgid_str,"num:#ff0088 %02d# fre:#ff0088 %02d# offset:#ff0088 %02d#",lcd_num, bbm_rx_freq_get()-2401,bbm_rx_freq_offset_get());
	lv_label_set_text(ui_speedinfo_id_obj,msgid_str);

	memset(msgnum_str,0,100);
	sprintf(msgnum_str,"mcs:#ff0088 %02x# evm:#ff0088 %d# sig:#ff0088 %d#",mcs_send,bbm_rx_evm_get(),bbm_rx_rssi_get());
	lv_label_set_text(ui_speedinfo_num_obj,msgnum_str);
}
#endif

// ============================================================================
// 魔法音效显示
// ============================================================================

// 魔法音效类型名称数组
const char *voice_name[] = {
	"normal",  // 正常
	"alien",   // 外星人
	"robot",   // 机器人
	"hight",   // 高音
	"deep",    // 低音
	"ough"     // 呃声
};

extern uint8_t sundtype;

/**
 * @brief 显示魔法音效类型
 * @details 在对讲页面显示当前选择的魔法音效类型
 */
void display_magicsoud_type(void)
{
#ifdef BABY_UI_MAGICSOUND
	if(camera_gvar.page_cur==PAGE_INTERCOM)  // 仅在对讲页面显示
	{
		memset(magicVoice_str,0,20);
		sprintf(magicVoice_str,"Voice:#ff0088 %s#",voice_name[sundtype]);
		lv_label_set_text(ui_voiceinfo_lable,magicVoice_str);
	}
#endif
}

// ============================================================================
// 对讲WiFi控制
// ============================================================================

/**
 * @brief 对讲页面WiFi断开处理
 * @details 退出对讲模式时断开WiFi连接并返回主页
 */
void intercom_wifi(void)
{
	if(camera_gvar.page_cur==PAGE_INTERCOM)  // 仅在对讲页面执行
	{
		#if  BABY_ROLE_SERVER

				if(get_net_pair_status())
					userPairstop();

				ieee80211_disassoc_all(WIFI_MODE_AP);
				os_memset(sys_cfgs.bssid, 0, 6);
				syscfg_save();
				
				os_printf("*** intercom_wifi ap out  *** \r\n");
				ipf_update_flag = 1;
				rahmen_open = 0;
				lcd_pair_success = 0;
				lv_page_select(PAGE_HOME);

		#else	
				if(get_net_pair_status())
					userPairstop();

				if (sys_cfgs.wifi_mode == WIFI_MODE_STA) {
					ieee80211_iface_stop(WIFI_MODE_STA);
					os_printf("*** intercom_wifi sta out  *** \r\n");
				}
				ipf_update_flag = 1;
				rahmen_open = 0;
				lcd_pair_success = 0;
				lv_page_select(PAGE_HOME);
		#endif
	}
}

// ============================================================================
// 通知对话框动画
// ============================================================================

/**
 * @brief 启动通知对话框动画
 * @param tm 显示时长（100ms为单位）
 */
void noticeAnimationStart(uint8_t tm)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA)||(camera_gvar.page_cur==PAGE_ALBUM))
	{
		lv_obj_clear_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   /// 显示对话框
		camera_gvar.notice_anim_times =tm;
		printf(" ## noticeAnimationStart timers=%d\n",camera_gvar.notice_anim_times);
	}
}

/**
 * @brief 停止通知对话框动画
 */
void noticeAnimationStop(void)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA)||(camera_gvar.page_cur==PAGE_ALBUM))
	{
		lv_obj_add_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   /// 隐藏对话框
		camera_gvar.notice_anim_times =0;
		printf(" ## noticeAnimationStop \n");
	}
}

/**
 * @brief 处理通知对话框显示过程
 * @details 倒计时结束后自动隐藏对话框
 */
void noticeDisplayProcess(void)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_CAMERA)||(camera_gvar.page_cur==PAGE_ALBUM))
	{
		if((camera_gvar.notice_anim_times)&&(camera_gvar.notice_anim_times!=255))  // 255表示永久显示
		{
			camera_gvar.notice_anim_times --;
			printf(" ## notice_anim_times=%d \n",camera_gvar.notice_anim_times);

			if(camera_gvar.notice_anim_times== 0)
			{
				lv_obj_add_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   /// 隐藏对话框
			}
		}
	}
}

// ============================================================================
// 音量显示控制
// ============================================================================

/**
 * @brief 渲染音量等级显示
 * @param vol 音量值（0-10）
 */
void render_vol_level(uint8_t vol)
{
	if(vol>0)
	{
		// 根据音量大小显示不同的图标
		if(vol>6)
			lv_label_set_text(ui_lisglabel, LV_SYMBOL_VOLUME_MAX);  // 大音量
		else
			lv_label_set_text(ui_lisglabel, LV_SYMBOL_VOLUME_MID);  // 中音量
		lv_obj_set_style_text_color(ui_lisglabel, lv_color_hex(0xFCA702), 0);  // 橙色
	}
	else
	{
		lv_label_set_text(ui_lisglabel, LV_SYMBOL_MUTE);  // 静音
		lv_obj_set_style_text_color(ui_lisglabel, lv_color_hex(0x6D6C6C), 0);  // 灰色
	}

	// 更新10格音量条显示
	for(uint8_t i=0 ; i<10;i++)
	{
		if(i<vol)
			lv_obj_set_style_bg_color(ui_volumeLevels[i], lv_color_hex(0xFCA702), LV_PART_MAIN | LV_STATE_DEFAULT );  // 橙色
		else
			lv_obj_set_style_bg_color(ui_volumeLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色
	}
}

/**
 * @brief 启动音量显示动画
 * @details 显示音量面板，持续500ms
 */
void volDisAnimationStart(void)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_ALBUM))
	{
		lv_obj_clear_flag( ui_volPanel, LV_OBJ_FLAG_HIDDEN );   /// 显示音量面板
		printf(" ## volDisAnimationStart \n");
		camera_gvar.volume_anim_times =5;  // 500ms显示时长
	}
}

/**
 * @brief 处理音量显示动画
 * @details 500ms后自动隐藏音量面板
 */
void volDisplayProcess(void)
{
	if((camera_gvar.page_cur==PAGE_INTERCOM)||(camera_gvar.page_cur==PAGE_ALBUM)) //camera page
	{
		if(camera_gvar.volume_anim_times)
		{
			camera_gvar.volume_anim_times --;
			printf(" ## volume_anim_times=%d \n",camera_gvar.volume_anim_times);

			if(camera_gvar.volume_anim_times== 0)
			{
				lv_obj_add_flag( ui_volPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
			}
		}

	}
	
}

void signalDisplayProcess(void)
{
	int32_t signal_strength=-100;
	int16_t signal_level=0;
	if(camera_gvar.page_cur==PAGE_INTERCOM || camera_gvar.page_cur==PAGE_HOME) //camera page or home page
	{
		signal_strength=bbm_rx_rssi_get();
		//printf(" ## rssi=%d \n",signal_strength);

		if(dispnum)
		{
			if(signal_strength>-60)
			{
				signal_level=4;
			}
			else if(signal_strength>-70)
			{
				signal_level=3;
			}
			else if(signal_strength>-80)
			{
				signal_level=2;
			}
			else if(signal_strength>-90)
			{
				signal_level=1;
			}
		}
		else
		{
			signal_level=0;
		}

		// 更新对讲页面的WiFi信号
		if(lv_obj_is_valid(ui_signalPanel))
		{
			for(uint8_t i=0 ; i<4;i++)
			{
				if(i<signal_level)
					lv_obj_set_style_bg_color(ui_signalLevels[i], lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT );
				else
					lv_obj_set_style_bg_color(ui_signalLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT );
			}
		}

		// 更新主页面的WiFi信号
		if(lv_obj_is_valid(ui_homeSignalPanel))
		{
			for(uint8_t i=0 ; i<4;i++)
			{
				if(i<signal_level)
					lv_obj_set_style_bg_color(ui_homeSignalLevels[i], lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT );
				else
					lv_obj_set_style_bg_color(ui_homeSignalLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT );
			}
		}
	}
}

uint8 conncet_flag;
void userPairStart(void)
{

	printf(" ## userPairStart \n");
	set_pair_mode(1);
	camera_gvar.pair_out_times =60;
	camera_gvar.pair_success=0;
	lcd_pair_success = 0;
	conncet_flag = 0;
	if(camera_gvar.page_cur==PAGE_INTERCOM) //camera page
	{	
		// visiable shot icon
		// sprintf(pair_str,"配对 时间:#ff0088 %02d# ",camera_gvar.pair_out_times);
		sprintf(pair_str,"配对 时间:%02d",camera_gvar.pair_out_times);
		lv_label_set_text(ui_pairTeimlabel,pair_str);	
		
		lv_obj_clear_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
	}
}

void userPairstop(void)
{
	printf(" ## userPairStop \n");
	set_pair_mode(0);
}
void userPairSuccess(void)
{
	printf(" ## userPairSuccess \n");
	camera_gvar.pair_success=1;
}


// void pairDisplayProcess(void)
// {
// 	if(camera_gvar.page_cur==PAGE_INTERCOM) //intercom page
// 	{
// 		// if(camera_gvar.pair_out_times)
// 		// {
// 		// 	camera_gvar.pair_out_times --;
// 		// 	printf(" ## pair_out_times=%d \n",camera_gvar.pair_out_times);

	
// 			if(camera_gvar.pair_success)
// 			{
// 				//lv_label_set_text(ui_pairTeimlabel,"配对 成功 ");	
					
// 				if(get_net_pair_status())
// 				{
// 					//camera_gvar.pair_out_times=12;
// 					set_pair_mode(0);
// 				}

// 				if(dispnum>0)
// 				{
// 					//lv_obj_add_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
// 					//lv_obj_set_style_bg_opa(ui_intercomPage, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
// 					//lv_obj_set_style_bg_color(ui_intercomPage, lv_color_hex(0x000000), 0);
// 					camera_gvar.pair_out_times =0;
// 					lcd_pair_success = 1;
// 				}
// 			}
// 			else
// 			{
// 				if(get_net_pair_status())
// 					set_pair_mode(0);
// 					//lv_obj_add_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
// 			}

// 		// }
// 	}
// }




void pairDisplayProcess(void)
{
	if(camera_gvar.page_cur==PAGE_INTERCOM) //intercom page
	{
		if(camera_gvar.pair_out_times)
		{
			if(camera_gvar.pair_success == 0)
				camera_gvar.pair_out_times --;             
			printf(" ## pair_out_times=%d \n",camera_gvar.pair_out_times);

			printf(" ## !! camera_gvar.pair_success =%d,sys_status.pair_success=%d \r\n",camera_gvar.pair_success,sys_status.pair_success);
			if(camera_gvar.pair_success)
			{
				lv_label_set_text(ui_pairTeimlabel,"配对 成功 ");	
					
				if(get_net_pair_status())
				{
					camera_gvar.pair_out_times=12;
					set_pair_mode(0);
				}

				printf(" ## !! dispnum =%d \n",dispnum);
				if(dispnum>0)
				{
					lv_obj_add_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
					//lv_obj_set_style_bg_opa(ui_intercomPage, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
					lv_obj_set_style_bg_color(ui_intercomPage, lv_color_hex(0x000000), 0);
					camera_gvar.pair_out_times =0;
					lcd_pair_success = 1;
				}
			}
			else
			{
				if(camera_gvar.pair_out_times== 0)
				{
					if(get_net_pair_status())
						set_pair_mode(0);

					lv_label_set_text(ui_pairTeimlabel,"配对 超时");	

					//lv_obj_add_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
				}	
				else
				{
					//sprintf(pair_str,"配对 时间:#ff0088 %02d# ",camera_gvar.pair_out_times);
					sprintf(pair_str,"配对 时间:%02d",camera_gvar.pair_out_times);
					lv_label_set_text(ui_pairTeimlabel,pair_str);	
				}
			}
			// if(!get_net_pair_status())
			// {
			// 	camera_gvar.pair_out_times=0;
			// 	lv_obj_add_flag( ui_pairPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
			// }	
		}
	}
}



	
void set_autoPowerOff_times(uint16_t tm)
{
#ifdef AUTO_POWER_OFF_ENABLE
	camera_gvar.autoPowerOff_times=tm;
#endif
}

void autoPowerOff_process(void)
{
#ifdef AUTO_POWER_OFF_ENABLE
	if(camera_gvar.autoPowerOff_times)
	{
		camera_gvar.autoPowerOff_times --;
		printf(" ## autoPowerOff_times=%d \n",camera_gvar.autoPowerOff_times);
		if(camera_gvar.autoPowerOff_times==0)
		{
			//power_off();
			if(camera_gvar.page_cur!=PAGE_POWEROFF)
				lv_page_select(PAGE_POWEROFF);
		}

	}
#endif
}

extern void delay_open_lcd_process(void);

uint8_t photo_flag;

extern uint8 pcm_flag ;
void timer_event(){
	static uint8_t half_flash =0;
	static uint8_t rec_num = 1;
	static uint32 timer_count = 0;
	static uint32 usb_tick = 0;
	static uint8_t usb_mode = 0;
	static uint8_t updata = 0;	
	struct lcdc_device *lcd_dev;
	struct vpp_device *vpp_dev;
	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);	
	vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);	

	takePhotoAnimationProcess(vpp_dev);
	nextprev_PressAnimationProcess();
	homePageIconFlash();
	settingPageFlash();

	if(camera_gvar.dly_save_cnt)
	{
		if(--camera_gvar.dly_save_cnt==0)
		{
			fly_info_save();
		}
	}
	
	delay_open_lcd_process();

	if((timer_count%5)== 0) // half second
	{
		

		if(updata !=pcm_flag)
		{
			printf(" ##updata=%d pcm_flag=%d \n",updata,pcm_flag);
			updata = pcm_flag;
			if(updata)
			{
				lv_obj_clear_flag( mic_img, LV_OBJ_FLAG_HIDDEN );   
			}else{
   				lv_obj_add_flag(mic_img, LV_OBJ_FLAG_HIDDEN);
			}
		}

	//	wifi_connect_process();

		batteryStatusProcess();

		volDisplayProcess();
		noticeDisplayProcess();
		signalDisplayProcess();

		display_magicsoud_type();

		sdcStatusProcess();
		//date_time_display();
		//musicPage_timer();
		// poweron back homepage
		if(camera_gvar.welcome_times)
		{
			camera_gvar.welcome_times--;
			if(camera_gvar.welcome_times==0)
			lv_page_select(camera_gvar.poweron_nextpage);
		}

	}

	if((timer_count%20) == 0){ // one second 
#ifdef DISPLAY_DEBUGINFO_ENABLE
		if(camera_gvar.page_cur == PAGE_INTERCOM)
			display_msg(rx_speed,tx_speed,dispnum,0x12356789);	
#endif

	}

	if((timer_count%10) == 0){ // one second 

		pairDisplayProcess();
		autoPowerOff_process();


		if(photo_flag)  // 配对后 检测对方是否退出
		{
			os_printf("photo_flag \r\n");
			photo_flag = 0;
			intercom_wifi(); //intercom状态
		}



		// if((camera_gvar.page_cur == PAGE_INTERCOM)||(camera_gvar.page_cur == PAGE_CAMERA))
		// { // recPage dv flash
		// 	if(rec_open){
		// 		lv_time_add(&rec_time);
		// 		lv_time_display(ui_RecTimeIconLabel,&rec_time,"#FF0000");	
		// 		rec_dv_flash(rec_num&BIT(0));
		// 		rec_num++;
				
		// 		if(is_bbmavi_running()==0) // 异常退出 取消时间继续加减
		// 		{
		// 			rec_open=0;
		// 			lv_time_reset(&rec_time);
		// 			lv_time_display(ui_RecTimeIconLabel,&rec_time,NULL);
		// 			lv_obj_add_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN); 
		// 			dv_flash_onoff(rec_open); //stop
		// 		}

		// 	}

		// }
	}
	
#if 1
	if((timer_count%40) == 0){
		if(scsi_count != usb_tick){
			usb_tick = scsi_count;
			if(usb_mode == 0){
				lv_page_select(PAGE_USB);
				usb_mode = 1;
			}
		}else{
			if(usb_mode == 1){
				usb_mode = 0;
				lv_page_select(PAGE_HOME);
			}
		}
	}
#endif
	timer_count++;
}

void lv_time_set(){
	static uint32_t user_data = 10;
	lv_timer_create(timer_event, 100,  &user_data);
}

void goto_dsleep(void)
{
	os_printf("#### goto_dsleep \n");
	// {
	// 	struct hgadc_v0* hgadc_tm;
	// 	hgadc_tm = (struct hgadc_v0*)dev_get(HG_ADC0_DEVID);
	// 	adc_close((struct adc_device *)(hgadc_tm));
	// }

	struct system_sleep_param sleep_args;
    memset(&sleep_args,0,sizeof(sleep_args));
    sleep_args.wkup_io_sel[0] = PA_14;
    sleep_args.sleep_ms = 0;
    sleep_args.wkup_io_en = 0x00;
    sleep_args.wkup_io_edge = 0x01;
    system_sleep(SYSTEM_SLEEP_TYPE_RTCC, &sleep_args);

}
void lv_page_poweron_menu_config()
{
	static lv_style_t poweonMenuStyle;

	lv_style_reset(&poweonMenuStyle);
	lv_style_init(&poweonMenuStyle);
	lv_style_set_width(&poweonMenuStyle, lv_obj_get_width(lv_scr_act()));
	lv_style_set_height(&poweonMenuStyle, lv_obj_get_height(lv_scr_act()));
	lv_style_set_bg_color(&poweonMenuStyle, lv_color_hex(0x000000));	//0x101018
	// lv_style_set_bg_opa(&menuPanelStyle, 255);	
	lv_style_set_shadow_color(&poweonMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&poweonMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&poweonMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_width(&poweonMenuStyle, 0);
	lv_style_set_radius(&poweonMenuStyle,0);
	lv_style_set_pad_all(&poweonMenuStyle, 0);
	lv_style_set_pad_gap(&poweonMenuStyle,0);

	ui_poweronPage = lv_obj_create(lv_scr_act());
	lv_obj_add_style(ui_poweronPage, &poweonMenuStyle, 0);
	lv_obj_clear_flag( ui_poweronPage, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	curPage_obj = ui_poweronPage;
	backlight_on();
}

void usr_close_adc()
{
	struct hgadc_v0* hgadc_tm;
	hgadc_tm = (struct hgadc_v0*)dev_get(HG_ADC0_DEVID);
	adc_close((struct adc_device *)(hgadc_tm));
	adc_delete_channel((struct adc_device *)(hgadc_tm),PIN_ADKEY_IO);
	adc_delete_channel((struct adc_device *)(hgadc_tm),BAT_ADC_IO);

}

void lv_page_poweroff_menu_config()
{
	static lv_style_t poweoffMenuStyle;

	lv_style_reset(&poweoffMenuStyle);
	lv_style_init(&poweoffMenuStyle);
	lv_style_set_width(&poweoffMenuStyle, lv_obj_get_width(lv_scr_act()));
	lv_style_set_height(&poweoffMenuStyle, lv_obj_get_height(lv_scr_act()));
	lv_style_set_bg_color(&poweoffMenuStyle, lv_color_hex(0x000000));	//0x101018
	// lv_style_set_bg_opa(&menuPanelStyle, 255);	
	lv_style_set_shadow_color(&poweoffMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&poweoffMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&poweoffMenuStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_width(&poweoffMenuStyle, 0);
	lv_style_set_radius(&poweoffMenuStyle,0);
	lv_style_set_pad_all(&poweoffMenuStyle, 0);
	lv_style_set_pad_gap(&poweoffMenuStyle,0);

	ui_poweroffPage = lv_obj_create(lv_scr_act());
	lv_obj_add_style(ui_poweroffPage, &poweoffMenuStyle, 0);
	lv_obj_clear_flag( ui_poweroffPage, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	curPage_obj = ui_poweroffPage;

	lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);


	os_sleep_ms(100);
	 power_holdoff();
	backlight_off();
	usr_close_adc();

	os_sleep_ms(100);
	goto_dsleep();


	while(1);
}




void lv_page_usb_config(){	
	static lv_style_t usbPage_style;	
	lv_style_reset(&usbPage_style);
	lv_style_init(&usbPage_style);
	lv_style_set_bg_color(&usbPage_style, lv_color_make(0x00, 0x00, 0x00));	
	lv_style_set_shadow_color(&usbPage_style, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&usbPage_style, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&usbPage_style, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_radius(&usbPage_style,0);

	ui_usbPage = lv_obj_create(lv_scr_act());//
	curPage_obj = ui_usbPage;
	lv_obj_set_size(ui_usbPage, SCALE_WIDTH, SCALE_HIGH);
	lv_obj_add_style(ui_usbPage, &usbPage_style, 0);
}





void power_holdoff(void)
{
#ifdef POWER_HOLD_PORT
	gpio_iomap_output(POWER_HOLD_PORT,GPIO_IOMAP_OUTPUT);
	gpio_set_val(POWER_HOLD_PORT,0);
#endif
}

void power_hold_init(void)
{
#ifdef POWER_HOLD_PORT
	gpio_iomap_output(POWER_HOLD_PORT,GPIO_IOMAP_OUTPUT);
	gpio_set_val(POWER_HOLD_PORT,1);
#endif
}

void lv_user_msg_send(void* key)
{
	printf("## lv_user_msg_send \n");
	lv_event_send(curPage_obj,USER_KEY_EVENT,key);
} 	

void lv_page_init(){
	k_task_handle_t rec_vfx_task_handle;

	//uvc_open = 0;		
	//enable_video_usb_to_lcd(0);	
	USER_KEY_EVENT=lv_event_register_id();
}


void poweron_welcome(void)
{
	struct lcdc_device *lcd_dev;
	struct vpp_device *vpp_dev;
	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);	
	vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);
	
	lcd_info.lcd_p0p1_state = 2;
	bbm_displaydecode_run =0;
	lcdc_set_video_en(lcd_dev,0);
	//vpp_close(vpp_dev);
	video_decode_mem  = video_decode_config_mem;
	video_decode_mem1 = video_decode_config_mem;
	video_decode_mem2 = video_decode_config_mem;


#if LCD_SET_ROTATE_180	
	lcdc_set_rotate_mirror(lcd_dev,0,LCD_ROTATE_180);
	jpg_dec_scale_del();
	set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
#else
	lcdc_set_rotate_mirror(lcd_dev,0,VEDIO_LAYER_ROTATE);
	jpg_dec_scale_del();
	set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
#endif
	// 优化：开机时不解码主页背景图片，因此也不需要配置JPEG解码器
	// JPEG解码器配置会在跳转到主页时进行（见cfg_vediop1_bg_img函数）
	jpg_decode_scale_config((uint32)video_decode_mem);

	// 优化：开机时不解码主页背景图片，直接进入开机页面以加快启动速度
	// 主页背景图片会在跳转到主页时再解码（见cfg_vediop1_bg_img函数）
	if(sys_cfgs.wifi_mode==WIFI_MODE_AP)
		memcpy(jpg_psram_mem,ui_bgLogo_ap,sizeof(ui_bgLogo_ap));
	 else
	 	memcpy(jpg_psram_mem,ui_bgLogo,sizeof(ui_bgLogo));

	jpg_decode_to_lcd((uint32)jpg_psram_mem,240,320,SCALE_WIDTH,SCALE_HIGH); // 显示主页背景图片到video层
	lcdc_set_video_en(lcd_dev,1); // 优化：先关闭video层，避免闪屏
	lv_page_poweron_menu_config(); // 注释掉旧的poweron页面，使用新的开机页面
	set_autoPowerOff_times(300);
	camera_gvar.welcome_times = 1; // 设置为1，第一次定时器回调时立即显示开机页面

	camera_gvar.pagebtn_index =0;
	camera_gvar.gametab_index =2;
	camera_gvar.poweron_nextpage=PAGE_PWERON;// 开机后先显示开机页面，然后自动跳转主页
	camSetParam.volumeSet =6 ;   //初始 音量设置(0-10);
	camSetParam.languageType=1;

	volume_adjust(camSetParam.volumeSet);


	backlight_init();

	backlight_on();

	// 立即显示开机页面
	lv_page_select(PAGE_PWERON);
}


#if 0
#define DATA_NUMS 512
typedef struct
{
  uint8_t data_buffer[DATA_NUMS];
  uint8_t data_check;
  
} user_info_t;  
user_info_t user_info;

void flash_rw_test(void)
{
	printf("data_buffer=[\n");
	for(uint16_t j=0;j<DATA_NUMS;j++)
		printf("%d ",user_info.data_buffer[j]);

	printf("]\n");
	
	for(uint16_t i=0;i<DATA_NUMS;i++)
	{
		user_info.data_buffer[i] =i;
	}

	spi_nor_sector_erase(flycfg_info.flash, flycfg_info.addr);
	spi_nor_write(flycfg_info.flash,flycfg_info.addr,(uint8*)&user_info,sizeof(user_info));

	while(1)
	{
		spi_nor_read(flycfg_info.flash,flycfg_info.addr,(uint8*)&user_info,sizeof(user_info));

		printf("data_buffer=[\n");
		for(uint16_t j=0;j<DATA_NUMS;j++)
			printf("%d ",user_info.data_buffer[j]);
		printf("]\n");
		
		for(uint16_t i=0;i<DATA_NUMS;i++)
		{
			user_info.data_buffer[i] = user_info.data_buffer[i] +1;
		}
		os_sleep_ms(1000);
		spi_nor_sector_erase(flycfg_info.flash, flycfg_info.addr);
		spi_nor_write(flycfg_info.flash,flycfg_info.addr,(uint8*)&user_info,sizeof(user_info));

	}
}
#endif


void fly_info_dlysave(uint8_t tm)
{
	camera_gvar.dly_save_cnt =tm;
}

void fly_info_save(void)
{
#if 0
	printf("##fly_info_save \n");
	spi_nor_sector_erase(flycfg_info.flash, flycfg_info.addr);
	spi_nor_write(flycfg_info.flash,flycfg_info.addr,(uint8*)&camSetParam,sizeof(cam_set_t));
#endif
}

// ============================================================================
// 恢复出厂设置相关函数
// ============================================================================

/**
 * 递归删除目录及其所有内容
 * @param path 目录路径
 * @return 0=成功, -1=失败
 */
static int recursive_delete_directory(const char *path)
{
    DIR dir;
    FILINFO fno;
    FRESULT ret;
    char fullpath[256];
    int deleted_count = 0;

    printf("【恢复出厂】进入目录: %s\n", path);

    // 打开目录
    ret = f_opendir(&dir, path);
    if(ret != FR_OK) {
        printf("【恢复出厂】无法打开目录 %s，错误码=%d\n", path, ret);
        return -1;
    }

    // 遍历目录
    while(1) {
        ret = f_readdir(&dir, &fno);
        if(ret != FR_OK || fno.fname[0] == 0) {
            break;  // 目录读取完毕
        }

        // 跳过 . 和 ..
        if(fno.fname[0] == '.') {
            continue;
        }

        // 构造完整路径
        // 修复：根据path是否以":"结尾来决定是否添加"/"
        // - 如果path="FLASH:"，则生成 "FLASH:DCIM"（不添加斜杠）
        // - 如果path="FLASH:DCIM"，则生成 "FLASH:DCIM/SUBDIR"（添加斜杠）
        if(path[strlen(path)-1] == ':') {
            // 路径以冒号结尾，不添加斜杠（如 FLASH:DCIM）
            snprintf(fullpath, sizeof(fullpath), "%s%s", path, fno.fname);
        } else {
            // 路径不以冒号结尾，添加斜杠分隔符（如 FLASH:DCIM/SUBDIR）
            snprintf(fullpath, sizeof(fullpath), "%s/%s", path, fno.fname);
        }

        // 如果是目录，递归删除
        if(fno.fattrib & AM_DIR) {
            printf("【恢复出厂】进入子目录: %s\n", fullpath);
            recursive_delete_directory(fullpath);
            // 删除空目录
            f_unlink(fullpath);
            printf("【恢复出厂】✓ 已删除目录: %s\n", fullpath);
        } else {
            // 删除文件
            ret = f_unlink(fullpath);
            if(ret == FR_OK) {
                printf("【恢复出厂】✓ 已删除文件: %s (%d bytes)\n", fno.fname, (int)fno.fsize);
                deleted_count++;
            } else {
                printf("【恢复出厂】✗ 删除失败: %s (错误码=%d)\n", fullpath, ret);
            }
        }
    }

    f_closedir(&dir);
    return deleted_count;
}

/**
 * 清除Flash中的所有文件和目录
 * @return 0=成功, -1=失败
 */
int factory_reset_clear_media_files(void)
{
    FRESULT ret;
    int total_deleted = 0;

    printf("\n========== 【恢复出厂】开始清除Flash所有文件 ==========\n");

    // ========== 新增：检查Flash文件系统挂载状态 ==========
    extern int flash_fatfs_is_ready(void);
    extern int flash_fatfs_get_state(void);
    extern void flash_fatfs_init(void);
    extern FATFS *flash_fs;

    int flash_state = flash_fatfs_get_state();
    printf("【恢复出厂】Flash当前状态: %d (0=未初始化, 1=初始化中, 2=就绪, 3=错误)\n", flash_state);

    if(!flash_fatfs_is_ready()) {
        printf("【恢复出厂】⚠️ Flash文件系统未就绪，尝试挂载...\n");

        // 尝试简单挂载（不重新初始化整个文件系统）
        ret = f_mount(flash_fs, "FLASH:", 1);
        printf("【恢复出厂】f_mount() 返回: %d (0=成功)\n", ret);

        if(ret != FR_OK) {
            printf("【恢复出厂】简单挂载失败，尝试完整初始化Flash文件系统...\n");

            // 尝试完整初始化（包括格式化等）
            flash_fatfs_init();

            // 再次检查状态
            flash_state = flash_fatfs_get_state();
            printf("【恢复出厂】初始化后Flash状态: %d\n", flash_state);

            if(!flash_fatfs_is_ready()) {
                printf("【恢复出厂】✗ Flash初始化失败，无法删除照片文件\n");
                printf("========== 【恢复出厂】操作失败 ==========\n\n");
                return -1;
            }
        }
        printf("【恢复出厂】✓ Flash文件系统挂载成功\n");
    } else {
        printf("【恢复出厂】✓ Flash文件系统已就绪\n");
    }

    // 确保挂载后再执行一次检查
    if(!flash_fatfs_is_ready()) {
        printf("【恢复出厂】✗ Flash仍未就绪，终止删除操作\n");
        printf("========== 【恢复出厂】操作失败 ==========\n\n");
        return -1;
    }
    // ========== Flash挂载检查完成 ==========

    // 方案1: 递归删除 FLASH: 根目录下的所有内容
    printf("【恢复出厂】开始扫描Flash根目录...\n");

    ret = recursive_delete_directory("FLASH:");

    if(ret < 0) {
        printf("【恢复出厂】⚠ 部分文件可能未清除，但继续执行\n");
    } else {
        total_deleted = ret;
        printf("【恢复出厂】✓ Flash文件清除完成！共删除 %d 个项目\n", total_deleted);
    }

    printf("========== 【恢复出厂】Flash文件清除完成 ==========\n\n");

    return 0;
}

/**
 * 重置运行时状态
 */
void factory_reset_runtime_state(void)
{
	printf("\n========== 【恢复出厂】开始重置运行时状态 ==========\n");

	// 1. 清空相册列表（释放链表内存）
	extern FileNode *album_list_head;
	extern FileNode *album_list_tail;
	extern FileNode *album_cur_selected;

	FileNode *cur = album_list_head;
	int freed_count = 0;

	while(cur) {
		FileNode *next = cur->next;
		custom_free_psram(cur);
		cur = next;
		freed_count++;
	}

	album_list_head = NULL;
	album_list_tail = NULL;
	album_cur_selected = NULL;

	printf("【恢复出厂】✓ 已释放 %d 个相册节点\n", freed_count);

	// 2. 重置相册索引
	camera_gvar.album_filenums = 0;
	camera_gvar.album_fileindex = 0;
	printf("【恢复出厂】✓ 相册索引已重置\n");

	// 3. 重置其他运行时状态
	camera_gvar.mp3_filenums = 0;
	camera_gvar.mp3_fileindex = 0;
	camera_gvar.pagebtn_index = 0;
	camera_gvar.setting_list_index = 0;
	camera_gvar.immediately_reflash_flag = 1;
	printf("【恢复出厂】✓ 运行时状态已重置\n");

	printf("========== 【恢复出厂】运行时状态重置完成 ==========\n\n");
}

/**
 * 恢复出厂设置：重置所有参数为默认值
 */
void camSetParam_default(void)
{
	printf("\n========== 【恢复出厂】开始恢复默认设置 ==========\n");

	// 保存原始值用于对比
	uint8_t old_lang = camSetParam.languageType;
	uint8_t old_vol = camSetParam.volumeSet;

	// 恢复默认值
	camSetParam.data_check = 0x55;           // 校验标记
	camSetParam.languageType = 1;            // 默认中文
	camSetParam.screenFreq = FREQ_50HZ;      // 默认50Hz
	camSetParam.cycleRecSet = C_TIME_OFF;    // 默认关闭循环录像
	camSetParam.screenProtectSet = P_TIME_OFF; // 默认关闭屏保
	camSetParam.autOffSet = O_TIME_OFF;      // 默认关闭自动关机
	camSetParam.vedioResSet = 0;             // 默认视频分辨率
	camSetParam.camResSet = 0;               // 默认拍照分辨率
	camSetParam.volumeSet = 6;               // 默认音量为6
	camSetParam.printMode = PRINT_GRAY;      // 默认打印模式
	camSetParam.printPure = PURE_MEDIUM;     // 默认打印浓度

	printf("【恢复出厂】语言: %d -> %d\n", old_lang, camSetParam.languageType);
	printf("【恢复出厂】音量: %d -> %d\n", old_vol, camSetParam.volumeSet);
	printf("【恢复出厂】✓ 系统参数已恢复默认值\n");

	// 立即应用新的音量设置
	volume_adjust(camSetParam.volumeSet);
	printf("【恢复出厂】✓ 音量设置已应用\n");

	// 保存到Flash
	fly_info_save();
	printf("【恢复出厂】✓ 设置已保存到Flash\n");

	printf("========== 【恢复出厂】默认设置恢复完成 ==========\n\n");
}

/**
 * 执行完整的恢复出厂设置
 * @return 0=成功, -1=失败
 */
int factory_reset_execute(void)
{
	printf("\n\n");
	printf("╔══════════════════════════════════════════════════════╗\n\r");
	printf("║       🔧 开始执行恢复出厂设置...                      ║\n\r");
	printf("╚══════════════════════════════════════════════════════╝\n\r");

	// 步骤1：清除所有媒体文件
	if(factory_reset_clear_media_files() != 0) {
		printf("【恢复出厂】⚠ 媒体文件清除部分失败，但继续执行\n");
		os_sleep_ms(100);
	}

	// 步骤2：重置运行时状态
	factory_reset_runtime_state();
	os_sleep_ms(100);

	// 步骤3：恢复默认设置
	camSetParam_default();
	os_sleep_ms(100);

	printf("╔══════════════════════════════════════════════════════╗\n\r");
	printf("║       ✅ 恢复出厂设置完成！                           ║\n\r");
	printf("╚══════════════════════════════════════════════════════╝\n\r");

	return 0;
}

void fly_info_read(void)
{
	#if 0
    spi_nor_read(flycfg_info.flash,flycfg_info.addr,(uint8*)&camSetParam,sizeof(cam_set_t));
	#endif
}

void fly_info_init(void)
{
	struct syscfg_info info;

	if (syscfg_info_get(&info)) {
       return ;
	}
	flycfg_info.flash = info.flash1;
    flycfg_info.addr =  info.flash1->size - info.flash1->sector_size;
    flycfg_info.size =  info.flash1->sector_size;

    printf("##flashsize =%x flycfg_info->addr=%x \n",info.flash1->size,flycfg_info.size);
    spi_nor_open(flycfg_info.flash);

    os_sleep_ms(10);
	fly_info_read();

    printf("##camSetParam.data_check=%x \n",camSetParam.data_check);

    if(camSetParam.data_check!=0x55)
    {
        camSetParam.data_check =0x55;

		//camSetParam_default();
		fly_info_save();
    }

}





void fly_demo(void)
{
	bat_det_init();
	soft_clock_init();

	fly_info_init();
	lv_page_init();
	poweron_welcome();
	lv_time_set();
	printf("## fly_demo 3\n");

}


void cfg_vediop1_bg_img(void)
{
	static uint8_t setFlag=0;
	struct lcdc_device *lcd_dev;
	struct vpp_device *vpp_dev;

	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);	
	vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);

#if 0
	if(gameSub_view==1)
		setFlag =0;
	if(setFlag)
	{

		if((camera_gvar.page_back==PAGE_HOME) || (camera_gvar.page_back==PAGE_GAME)||\
		 (camera_gvar.page_back==PAGE_MUSIC)||(camera_gvar.page_back==PAGE_SET))
		 {
			printf("\n ## cfg_vediop1_bg_img 1 gameSub_view=%d ",gameSub_view);
			return;
		 }
		
	}
	setFlag=1;
#endif
	printf("\n ## cfg_vediop1_bg_img 2");
	lcd_info.lcd_p0p1_state = 2;
	lcdc_set_video_en(lcd_dev,0);
	//vpp_close(vpp_dev);
	video_decode_mem  = video_decode_config_mem;
	video_decode_mem1 = video_decode_config_mem;
	video_decode_mem2 = video_decode_config_mem;

#if LCD_SET_ROTATE_180	
	lcdc_set_rotate_mirror(lcd_dev,0,LCD_ROTATE_180);
	jpg_dec_scale_del();
	set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
#else
	lcdc_set_rotate_mirror(lcd_dev,0,VEDIO_LAYER_ROTATE);
	jpg_dec_scale_del();
	set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
#endif

	jpg_decode_scale_config((uint32)video_decode_mem);
	
	if(sys_cfgs.wifi_mode==WIFI_MODE_AP)
		memcpy(jpg_psram_mem,ui_bgLogo_ap,sizeof(ui_bgLogo_ap));
	else
		memcpy(jpg_psram_mem,ui_bgLogo,sizeof(ui_bgLogo));
	jpg_decode_to_lcd((uint32)jpg_psram_mem,240,320,SCALE_WIDTH,SCALE_HIGH);
	lcdc_set_video_en(lcd_dev,1); //1		 close or open vedio background 
}

// 开机页面定时器
static lv_timer_t *boot_timer = NULL;

// 开机页面定时器回调
static void boot_timer_callback(lv_timer_t *timer)
{
	if (boot_timer != NULL)
	{
		lv_timer_del(boot_timer);
		boot_timer = NULL;
	}
	// 跳转到主页面
	lv_page_select(PAGE_HOME);
}

// 开机页面初始化
void ui_bootPage_screen_init()
{
	ui_bootPage = lv_obj_create(lv_scr_act());
	lv_obj_set_size(ui_bootPage, lv_pct(100), lv_pct(100));

	// 设置开机页面背景色（使用蓝色，避免白色闪屏）
	lv_obj_set_style_bg_color(ui_bootPage, lv_color_hex(0x000000), 0);
	lv_obj_set_style_bg_opa(ui_bootPage, 255, 0);

	curPage_obj = ui_bootPage;

	// 显示开机图片
	lv_obj_t *boot_img = lv_img_create(ui_bootPage);
	lv_img_set_src(boot_img, &openpage);
	lv_obj_set_align(boot_img, LV_ALIGN_CENTER);
	lv_obj_set_size(boot_img, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

	// 创建定时器，500ms后自动跳转到主页（优化：从2000ms缩短到500ms以加快启动速度）
	boot_timer = lv_timer_create(boot_timer_callback, 500, NULL);
}

extern uint8_t pro_page_cur;
extern uint8_t un_viewSwitch_flag;
void lv_page_select(uint8_t page)
{
	uint8_t name[16];
	struct lcdc_device *lcd_dev;
	struct vpp_device *vpp_dev;

	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);
	vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);

	// 删除开机定时器，防止在任何页面跳转时触发自动跳转回主页面
	if(boot_timer != NULL){
		lv_timer_del(boot_timer);
		boot_timer = NULL;
		printf("## boot timer deleted in lv_page_select \n");
	}

	camera_gvar.page_back = camera_gvar.page_cur;
	camera_gvar.page_cur = page;
	printf("camera_gvar.page_cur:%d\r\n",page);
	pro_page_cur=camera_gvar.page_cur;

	// 开机页面
	if(page == PAGE_PWERON){
		if(curPage_obj){
			lv_obj_del(curPage_obj);
			printf("## boot page: delete curPage_obj \n");
			curPage_obj = NULL;
		}
		ui_bootPage_screen_init();
	}
	else if(page == PAGE_HOME){
#ifdef  P0P1_SWITCH
	{
		delay_open_lcd_flash(1);
		os_sleep_ms(10);
		extern volatile uint8_t p0p1_switch_flag;
		if((camera_gvar.page_back==PAGE_INTERCOM)&&(p0p1_switch_flag==1))
		{
			view_switch(1);
		}
		bbm_displaydecode_run =0;
	}
#endif

		cfg_vediop1_bg_img();

		if(curPage_obj){
			//lv_obj_clean(curPage_obj);
			lv_obj_del(curPage_obj);

			printf("## come to here \n");
			curPage_obj = NULL;
		}

		ui_homePage_screen_init();		
	}
	else if(page == PAGE_INTERCOM){	
#if 1
	#ifdef  P0P1_SWITCH
		{
			extern volatile uint8_t p0p1_switch_flag;
			extern uint8_t viewSwitch_flag;
			viewSwitch_flag=1;
			p0p1_switch_flag=0;
			delay_open_lcd_flash(6);
			os_sleep_ms(10);
		}
	#endif
		lcd_info.lcd_p0p1_state = 3;
		//lcdc_set_video_en(lcd_dev,0);
		//vpp_close(vpp_dev);
		//vpp_open(vpp_dev);
		
		video_decode_mem  = video_decode_config_mem;
		video_decode_mem1 = video_decode_config_mem1;
		video_decode_mem2 = video_decode_config_mem2;

		//lcdc_set_rotate_p0_up(lcd_dev,1); // p0 up
		lcdc_set_rotate_p0p1_start_location(lcd_dev,(SCALE_WIDTH-120-2),6,0,0);

		jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180	
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
		#else
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
		#endif
		
		jpg_decode_scale_config((uint32_t)video_decode_mem);
		
		set_lcd_photo0_config(96,128,0);

		
		scale_to_lcd_config();

#else
		lcd_info.lcd_p0p1_state = 2;
		//lcdc_set_video_en(lcd_dev,0);
		//vpp_close(vpp_dev);
		vpp_open(vpp_dev);
		
		video_decode_mem  = video_psram_mem;
		video_decode_mem1 = video_psram_mem1;
		video_decode_mem2 = video_psram_mem2;
		//video_decode_mem  = video_psram_mem;
		// video_decode_mem1 = video_psram_mem;
		// video_decode_mem2 = video_psram_mem;

		jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180	
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
		#else
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
		#endif
		jpg_decode_scale_config((uint32_t)video_decode_mem);
#endif

		//memcpy(jpg_psram_mem,ui_bgUsb,sizeof(ui_bgUsb));
		//jpg_decode_to_lcd((uint32)jpg_psram_mem,320,240,SCALE_WIDTH,SCALE_HIGH);

		lcdc_set_video_en(lcd_dev,1);
		bbm_displaydecode_run =1;
		un_viewSwitch_flag = 0;
		lcd_pair_success = 0;
		rec_open  = 0;
		photo_flag = 0;
		if(curPage_obj){
			//lv_obj_clean(curPage_obj);
			lv_obj_del(curPage_obj);
			printf("## come to here \n");
			curPage_obj = NULL;
		}

		ui_intercomPage_screen_init();		

	}
	else if(page == PAGE_CAMERA){
	#ifdef  P0P1_SWITCH
		{
			delay_open_lcd_flash(3);
			os_sleep_ms(10);
			extern volatile uint8_t p0p1_switch_flag;
			if((camera_gvar.page_back==PAGE_INTERCOM)&&(p0p1_switch_flag==1))
			{
				view_switch(1);
			}
			bbm_displaydecode_run =0;
		}
	#endif
#if 0
		//lcdc_set_video_en(lcd_dev,0);
		//vpp_close(vpp_dev);
		vpp_open(vpp_dev);
		
		video_decode_mem  = video_decode_config_mem;
		video_decode_mem1 = video_decode_config_mem1;
		video_decode_mem2 = video_decode_config_mem2;

		//lcdc_set_rotate_p0_up(lcd_dev,1); // p0 up
		lcdc_set_rotate_p0p1_start_location(lcd_dev,(SCALE_WIDTH-120-6),6,0,0);

		jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180	
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
		#else
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
		#endif
		
		jpg_decode_scale_config((uint32_t)video_decode_mem);
		
		set_lcd_photo0_config(120,90,0);

		
		scale_to_lcd_config();
#else
		lcd_info.lcd_p0p1_state = 1;
		//lcdc_set_video_en(lcd_dev,0);
		//vpp_close(vpp_dev);
		//rahmen_open = 0;
		//vpp_open(vpp_dev);

		lcdc_set_rotate_p0p1_start_location(lcd_dev,0,0,0,0);

		set_lcd_photo0_config(SCALE_WIDTH,SCALE_HIGH,0);

		scale_to_lcd_config();

		lcdc_set_video_en(lcd_dev,1);
#endif
		if(curPage_obj){
			//lv_obj_clean(curPage_obj);
			lv_obj_del(curPage_obj);
			printf("## come to here \n");
			curPage_obj = NULL;
		}

		ui_cameraPage_screen_init();		
	}
	else if(page == PAGE_ALBUM){
	#ifdef  P0P1_SWITCH
		{
			delay_open_lcd_flash(3);
			os_sleep_ms(10);
			extern volatile uint8_t p0p1_switch_flag;
			if((camera_gvar.page_back==PAGE_INTERCOM)&&(p0p1_switch_flag==1))
			{
				view_switch(1);
			}
			bbm_displaydecode_run =0;
		}
	#endif
		lcd_info.lcd_p0p1_state = 2;
		//lcdc_set_video_en(lcd_dev,0);
		video_decode_mem  = video_decode_config_mem;
		video_decode_mem1 = video_decode_config_mem;
		video_decode_mem2 = video_decode_config_mem;	
		bbm_displaydecode_run =0;

		#if 1
		free_album_list();
		#else
		if(ablumlist)
		{
			custom_free_psram(ablumlist);
			ablumlist=NULL;
		}
		#endif

		// ==================== 相册扫描前确保Flash已挂载 ====================
		os_printf("\n[相册] 进入相册页面，检查Flash状态...\n");

		// 检查Flash状态（只检查，不自动重新挂载，避免格式化照片）
		extern int flash_fatfs_is_ready(void);
		extern int flash_fatfs_get_state(void);
		int state = flash_fatfs_get_state();
		os_printf("[相册] Flash状态: %d (0=未初始化, 1=初始化中, 2=就绪, 3=错误)\n", state);

		if(!flash_fatfs_is_ready()) {
			os_printf("[相册] ⚠️  Flash未就绪，可能无法读取照片\n");
		} else {
			os_printf("[相册] ✅ Flash已就绪，开始扫描\n");
		}

		os_printf("[相册] 开始扫描相册文件...\n");
		// =========================================================================

		camera_gvar.album_filenums=scan_album_files();


		jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180	
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
		#else
		set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
		#endif
		jpg_decode_scale_config((uint32)video_decode_mem);

		if(camera_gvar.album_filenums)
		{
			#if 1
			album_cur_selected = album_list_tail;
			print_album_list();
			// 修改：将相册预览路径从SD卡改为Flash
			// 原路径：sprintf(...,"%s%s","0:DCIM/",...)
			// 新路径：sprintf(...,"%s%s","FLASH:DCIM/",...)
			sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",album_cur_selected->name);
			album_file_preview(name_rec_photo,album_cur_selected->filetype);	
			#else
			camera_gvar.album_fileindex =(camera_gvar.album_filenums-1);
			printf("ablumlist[%d].name:%s \n",camera_gvar.album_fileindex,ablumlist[camera_gvar.album_fileindex].name);
			// 修改：将相册列表路径从SD卡改为Flash
			// 原路径：sprintf(...,"%s%s","0:DCIM/",...)
			// 新路径：sprintf(...,"%s%s","FLASH:DCIM/",...)
			sprintf((char *)name_rec_photo,"%s%s","FLASH:DCIM/",ablumlist[camera_gvar.album_filenums-1].name);

			printf("name_rec_photo:%s\r\n",name_rec_photo);
			album_file_preview(name_rec_photo,ablumlist[camera_gvar.album_fileindex].filetype);	
			#endif
		}
		
		lcdc_set_video_en(lcd_dev,1);
		//vpp_close(vpp_dev);

		if(curPage_obj){
			//lv_obj_clean(curPage_obj);
			lv_obj_del(curPage_obj);
			printf("## come to here \n");
			curPage_obj = NULL;
		}

		ui_albumPage_screen_init();
	}
	else if(page == PAGE_ALBUM_9){
		// 九宫格相册页面初始化
		lcd_info.lcd_p0p1_state = 2;
		bbm_displaydecode_run = 0;

		// 扫描相册文件
		camera_gvar.album_filenums = scan_album_files();

		jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180
		set_lcd_photo1_config(SCALE_WIDTH, SCALE_HIGH, 1);
		#else
		set_lcd_photo1_config(SCALE_WIDTH, SCALE_HIGH, 0);
		#endif
		jpg_decode_scale_config((uint32)video_decode_mem);

		// 删除旧的页面对象
		if(curPage_obj){
			lv_obj_del(curPage_obj);
			curPage_obj = NULL;
		}

		// 初始化九宫格相册页面
		ui_albumPage_9_flash_screen_init();
	}
	else if(page == PAGE_USB)
	{
			lcd_info.lcd_p0p1_state = 2;
			lcdc_set_video_en(lcd_dev,0);
			vpp_close(vpp_dev);

			video_decode_mem  = video_psram_mem;
			video_decode_mem1 = video_psram_mem;
			video_decode_mem2 = video_psram_mem;
			jpg_dec_scale_del();
		#if LCD_SET_ROTATE_180	
			set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,1);
		#else
			set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
		#endif
			jpg_decode_scale_config((uint32)video_decode_mem);
			memcpy(jpg_psram_mem,ui_bgUsb,sizeof(ui_bgUsb));
			jpg_decode_to_lcd((uint32)jpg_psram_mem,240,320,SCALE_WIDTH,SCALE_HIGH);
			lcdc_set_video_en(lcd_dev,1);
			
			if(curPage_obj){
			lv_obj_clean(curPage_obj);
			printf("## come to here \n");
			curPage_obj = NULL;
			}
			lv_page_usb_config();
	}
	
	else if(page == PAGE_POWEROFF)
	{
			// lcd_info.lcd_p0p1_state = 2;
			// lcdc_set_video_en(lcd_dev,0);
			// vpp_close(vpp_dev);
			bbm_displaydecode_run =0;

			if(curPage_obj){
				lv_obj_clean(curPage_obj);
				printf("## come to here \n");
				curPage_obj = NULL;
			}
			lv_page_poweroff_menu_config();

	}else if(page == PAGE_SETTING){
		lcd_info.lcd_p0p1_state = 2;
		bbm_displaydecode_run = 0;

		if(curPage_obj){
			lv_obj_del(curPage_obj);
			printf("## PAGE_SETTING: delete curPage_obj \n");
			curPage_obj = NULL;
		}
		if(setting_group == NULL) setting_group = lv_group_create();
		lv_indev_set_group(indev_keypad, setting_group);
		ui_settingPage_screen_init();
	camera_gvar.page_cur = PAGE_SETTING;
	}
}

/**
 * @brief Flash 文件系统读写测试函数
 * @return 0-成功, 其他-失败
 *
 * 测试流程:
 * 1. 创建 FLASH:DCIM 目录
 * 2. 写入测试文件
 * 3. 读取并验证内容
 */
int flash_test_write_read(void)
{
    FIL file;
    DIR dir;
    FRESULT res;
    UINT bw, br;
    char test_data[] = "Flash Test - Hello World!";
    char read_buf[64] = {0};

    printf("\n========== Flash 文件系统测试 ==========\n");

    // 1. 创建 DCIM 目录
    printf("[1] 创建 FLASH:DCIM 目录...\n");
    res = f_mkdir("FLASH:DCIM");
    if (res == FR_OK) {
        printf("     ✓ 目录创建成功\n");
    } else if (res == FR_EXIST) {
        printf("     ✓ 目录已存在\n");
    } else {
        printf("     ✗ 目录创建失败: %d\n", res);
        return -1;
    }

    // 2. 写入测试文件
    printf("[2] 写入测试文件 FLASH:DCIM/test.txt...\n");
    res = f_open(&file, "FLASH:DCIM/test.txt", FA_WRITE | FA_CREATE_ALWAYS);
    if (res != FR_OK) {
        printf("     ✗ 文件打开失败: %d\n", res);
        return -2;
    }

    res = f_write(&file, test_data, strlen(test_data), &bw);
    f_close(&file);

    if (res != FR_OK || bw != strlen(test_data)) {
        printf("     ✗ 文件写入失败: res=%d, written=%d/%d\n", res, bw, (int)strlen(test_data));
        return -3;
    }
    printf("     ✓ 写入成功: %d 字节\n", bw);

    // 3. 读取测试文件
    printf("[3] 读取测试文件 FLASH:DCIM/test.txt...\n");
    res = f_open(&file, "FLASH:DCIM/test.txt", FA_READ);
    if (res != FR_OK) {
        printf("     ✗ 文件打开失败: %d\n", res);
        return -4;
    }

    res = f_read(&file, read_buf, sizeof(read_buf) - 1, &br);
    f_close(&file);

    if (res != FR_OK) {
        printf("     ✗ 文件读取失败: %d\n", res);
        return -5;
    }
    read_buf[br] = '\0';
    printf("     ✓ 读取成功: %d 字节\n", br);
    printf("     内容: \"%s\"\n", read_buf);

    // 4. 验证数据
    printf("[4] 验证数据...\n");
    if (strcmp(test_data, read_buf) == 0) {
        printf("     ✓ 数据验证通过！\n");
    } else {
        printf("     ✗ 数据不匹配！\n");
        printf("       期望: \"%s\"\n", test_data);
        printf("       实际: \"%s\"\n", read_buf);
        return -6;
    }

    // 5. 列出目录内容
    printf("[5] 列出 FLASH:DCIM 目录内容...\n");
    res = f_opendir(&dir, "FLASH:DCIM");
    if (res == FR_OK) {
        FILINFO fno;
        int count = 0;
        while (((f_readdir(&dir, &fno)) == FR_OK) && fno.fname[0]) {
            printf("     - %s (%d bytes)\n", fno.fname, (int)fno.fsize);
            count++;
        }
        f_closedir(&dir);
        printf("     ✓ 共 %d 个文件\n", count);
    } else {
        printf("     ✗ 目录打开失败: %d\n", res);
    }

    printf("========== 测试完成: 通过 ==========\n\n");
    return 0;
}

/**
 * @brief 保存照片数据到 Flash
 * @param data 照片数据缓冲区
 * @param size 数据大小
 * @return 0-成功, 其他-失败
 */
int flash_test_save_photo_data(const uint8_t *data, uint32_t size)
{
    FIL file;
    FRESULT res;
    UINT bw;
    char filename[64];

    if (data == NULL || size == 0) {
        printf("错误: 无效的参数\n");
        return -1;
    }

    // 生成文件名: FLASH:DCIM/PHOTO_001.JPG
    sprintf(filename, "FLASH:DCIM/PHOTO_%03d.JPG", flash_photo_count++);

    printf("保存照片到 Flash: %s (%d bytes)\n", filename, size);

    // 确保目录存在
    f_mkdir("FLASH:DCIM");

    // 打开文件
    res = f_open(&file, filename, FA_WRITE | FA_CREATE_ALWAYS);
    if (res != FR_OK) {
        printf("文件打开失败: %d\n", res);
        return -2;
    }

    // 写入数据
    res = f_write(&file, data, size, &bw);
    f_close(&file);

    if (res != FR_OK || bw != size) {
        printf("文件写入失败: res=%d, written=%d/%d\n", res, bw, size);
        return -3;
    }

    printf("保存成功: %d 字节\n", bw);
    return 0;
}

/**
 * @brief 从 Flash 加载照片数据
 * @param data 照片数据缓冲区
 * @param size 输入:缓冲区大小, 输出:实际读取大小
 * @return 0-成功, 其他-失败
 */
int flash_test_load_photo_data(uint8_t *data, uint32_t *size)
{
    FIL file;
    FRESULT res;
    UINT br;
    char filename[] = "FLASH:DCIM/PHOTO_000.JPG";

    if (data == NULL || size == NULL || *size == 0) {
        printf("错误: 无效的参数\n");
        return -1;
    }

    printf("从 Flash 读取照片: %s\n", filename);

    // 打开文件
    res = f_open(&file, filename, FA_READ);
    if (res != FR_OK) {
        printf("文件打开失败: %d (文件可能不存在)\n", res);
        return -2;
    }

    // 检查文件大小
    if (f_size(&file) > *size) {
        printf("错误: 缓冲区太小 (需要 %d, 提供 %d)\n", (int)f_size(&file), (int)*size);
        f_close(&file);
        return -3;
    }

    // 读取数据
    res = f_read(&file, data, f_size(&file), &br);
    *size = br;
    f_close(&file);

    if (res != FR_OK) {
        printf("文件读取失败: %d\n", res);
        return -4;
    }

    printf("读取成功: %d 字节\n", br);
    return 0;
}

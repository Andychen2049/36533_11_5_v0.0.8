/*******************************************************************************
 * 文件名: ui_cameraPage.c
 * 描述  : 相机页面UI实现文件
 *         包含相机界面的初始化、按键事件处理、前后摄像头切换等功能
 * 作者  :
 * 日期  :2026年1月14日14:12:14
 ******************************************************************************/

/*******************************************************************************
 * 头文件包含
 ******************************************************************************/
#include "sys_config.h"          // 系统配置
#include "typesdef.h"            // 类型定义
#include "lib/video/dvp/cmos_sensor/csi.h"  // CSI摄像头接口
#include "dev.h"                 // 设备接口
#include "devid.h"               // 设备ID定义
#include "hal/gpio.h"            // GPIO硬件抽象层
#include "hal/lcdc.h"            // LCD控制器硬件抽象层
#include "hal/spi.h"             // SPI硬件抽象层
#include "osal/irq.h"            // 操作系统抽象层-中断
#include "osal/string.h"         // 操作系统抽象层-字符串
#include "dev/vpp/hgvpp.h"       // 视频预处理设备
#include "dev/scale/hgscale.h"   // 缩放设备
#include "dev/jpg/hgjpg.h"       // JPEG编解码设备
#include "dev/lcdc/hglcdc.h"     // LCD控制器设备
#include "osal/semaphore.h"      // 操作系统抽象层-信号量
//#include "lib/sdhost/sdhost.h" // SD卡主机
#include "lib/lcd/lcd.h"         // LCD驱动
#include "lib/lcd/gui.h"         // GUI框架
#include "dev/vpp/hgvpp.h"       // 视频预处理设备
#include "dev/csi/hgdvp.h"       // DVP设备
#include "lib/video/dvp/jpeg/jpg.h"  // JPEG处理
#include "hal/dma.h"             // DMA硬件抽象层
#include "lv_demo_widgets.h"     // LVGL演示控件
#include "openDML.h"             // OpenDML AVI格式
#include "osal/mutex.h"          // 操作系统抽象层-互斥锁
#include "avidemux.h"            // AVI解复用
#include "playback/playback.h"   // 播放功能
#include "lib/vef/video_ef.h"    // 视频特效
#include "vpp_ipf_src.h"         // IPF图像处理源
#include "lib/umac/ieee80211.h"  // WiFi协议栈

#include "keyScan.h"             // 按键扫描
#include "../lvgl.h"             // LVGL图形库
#include "ui_language.h"         // UI语言设置
#include "fly_demo.h"            // 演示应用主文件
#include "clock_app.h"           // 时钟应用
#include "syscfg.h"              // 系统配置
#include "sonic_process.h"       // 声音处理
#include "magic_sound.h"         // 魔法音效
#include "vpp_ipf_src.h"         // IPF图像处理源
#include "play_pcmtone.h"        // PCM音调播放

/*******************************************************************************
 * 外部变量声明
 ******************************************************************************/
extern volatile uint8_t bbm_displaydecode_run;  // BBM显示解码运行标志
extern Vpp_stream photo_msg;                    // VPP照片消息结构体
extern lcd_msg lcd_info;                        // LCD消息结构体
extern volatile vf_cblk g_vf_cblk;              // 视频帧控制块
extern gui_msg gui_cfg;                         // GUI配置结构体

extern volatile uint8_t itp_finish;             // ITP完成标志

/*******************************************************************************
 * 外部函数声明
 ******************************************************************************/
extern uint32_t get_takephoto_thread_status();  // 获取拍照线程状态
extern uint8_t get_bbm_take_photo_status(void); // 获取BBM拍照状态
extern void bbm_take_photo(uint8_t num);        // BBM拍照函数
extern int bbm_start_record(void);              // BBM开始录像
extern void bbm_stop_record(void);              // BBM停止录像
extern void client_send_wakeup_cmd(uint8_t cnt);// 发送唤醒命令
extern void client_send_sleep_cmd(uint8_t cnt); // 发送休眠命令

/*******************************************************************************
 * 函数实现
 ******************************************************************************/

/*******************************************************************************
 * 函数名称: doubleSenor_pdn_set
 * 功能描述: 双传感器电源PDN（Power Down）设置
 *           根据camera_gvar.camera_switch选择激活前摄或后摄
 * 输入参数: 无
 * 返 回 值: 无
 ******************************************************************************/
void doubleSenor_pdn_set(void)
{
	// 设置前摄PDN引脚为输出模式并拉高（关闭前摄）
	gpio_iomap_output(PIN_DVP_PDN1,GPIO_IOMAP_OUTPUT);
	gpio_set_val(PIN_DVP_PDN1,1);

	// 设置后摄PDN引脚为输出模式并拉高（关闭后摄）
	gpio_iomap_output(PIN_DVP_PDN,GPIO_IOMAP_OUTPUT);
	gpio_set_val(PIN_DVP_PDN,1);

	os_sleep_ms(20);  // 延时20ms等待稳定

	// 根据camera_switch选择激活对应摄像头
	if(camera_gvar.camera_switch)
	{
		// camera_switch=1：拉低PDN1，激活前摄
		gpio_set_val(PIN_DVP_PDN1,0);
	}
	else
	{
		// camera_switch=0：拉低PDN，激活后摄
		gpio_set_val(PIN_DVP_PDN,0);
	}
}

/*******************************************************************************
 * 函数名称: dvp_frontback_exchange
 * 功能描述: 前后摄像头切换函数
 *           关闭当前摄像头，重新配置并打开目标摄像头
 * 输入参数: 无
 * 返 回 值: 无
 ******************************************************************************/
void dvp_frontback_exchange(void)
{
	// 获取JPEG设备句柄
	struct jpg_device * jpeg0_dev = (struct jpg_device *)dev_get(HG_JPG0_DEVID);

#if DVP_EN
	// 获取DVP和VPP设备句柄
	struct dvp_device *dvp_device = (struct dvp_device*)dev_get(HG_DVP_DEVID);
	struct vpp_device *vpp_device = (struct vpp_device*)dev_get(HG_VPP_DEVID);
#endif

	os_printf("%s %d\r\n",__FUNCTION__);

	// 打印机使能（代码预留）

	{
#if DVP_EN
		// 关闭两个摄像头的PDN引脚
		gpio_iomap_output(PIN_DVP_PDN,GPIO_IOMAP_OUTPUT);
		gpio_set_val(PIN_DVP_PDN,1);
		gpio_iomap_output(PIN_DVP_PDN1,GPIO_IOMAP_OUTPUT);
		gpio_set_val(PIN_DVP_PDN1,1);

		// 关闭JPEG、DVP、VPP设备
		jpg_close(jpeg0_dev);
		dvp_close(dvp_device);
		vpp_close(vpp_device);

		bool csi_ret;
		bool csi_cfg();
		bool csi_open();

	#if SDH_I2C2_REUSE
		// SDH与I2C2引脚复用处理
		uint32 sdhost_i2c2_exchange(int sdh_stop_en);
		sdhost_i2c2_exchange(1);  // 停止SDH，释放I2C引脚
	#endif
		// 重新配置CSI
		csi_ret = csi_cfg();
		if(csi_ret)
			csi_open();

		// 重新打开JPEG设备
		jpg_open(jpeg0_dev);
	#if SDH_I2C2_REUSE
		sdhost_i2c2_exchange(0);  // 恢复SDH
	#endif

#endif
	}
}


/*******************************************************************************
 * 函数名称: ui_event_cameraPage
 * 功能描述: 相机页面事件处理函数
 *           处理按键事件（拍照、录像、返回等）和点击事件
 * 输入参数: e - LVGL事件结构体指针
 * 返 回 值: 无
 ******************************************************************************/
void ui_event_cameraPage(lv_event_t * e){
	uint32_t* key_val = (uint32_t*)e->param;  // 获取按键值
	lv_event_code_t code = lv_event_get_code(e);  // 获取事件代码

	// 定义设备结构体指针
	struct vpp_device *vpp_dev;
	struct scale_device *scale_dev;
	struct dma_device *dma1_dev;
	uint32_t retval = 0;

	// 获取各设备句柄
	dma1_dev = (struct dma_device *)dev_get(HG_M2MDMA_DEVID);
	vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);
	scale_dev = (struct scale_device *)dev_get(HG_SCALE1_DEVID);

	// 处理用户按键事件
	if(code==USER_KEY_EVENT)
	{
		switch(*key_val)
		{
			case AD_UP:        // 向上键（暂未实现）
			break;

			case AD_DOWN:      // 向下键（暂未实现）
			break;

			case AD_LEFT:      // 向左键（暂未实现）
			break;

			case AD_RIGHT:     // 向右键（暂未实现）
			// 以下为摄像头切换功能（已注释）
			// case KEY_CAMERA_SWITCH:
			// //os_sleep_ms(500);
			// if(rec_open == 0){
			// 	{
			// 		extern	volatile uint8_t sdh_init_flag;
			// 		if(sdh_init_flag)
			// 		break;
			// 	}
			// 	delay_open_lcd_flash(10);
			// 	camera_gvar.camera_switch = !camera_gvar.camera_switch;
			// 	printf("##camera_gvar.camera_switch =%d \n\r",camera_gvar.camera_switch);
			// 	dvp_frontback_exchange();
			// }
			// break;
			case AD_D:
			case KEY_BACK:     // 返回键：停止录像并返回主页

			// 如果正在录像，先停止录像
			if(rec_open)
			{
				bbm_stop_record();
				rec_open = 0;
				// lv_time_reset(&rec_time);
				// lv_time_display(ui_RecTimeIconLabel,&rec_time,NULL);
				// lv_obj_add_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN);
				// dv_flash_onoff(rec_open); //stop
			}

			// 返回主页
			lv_page_select(PAGE_HOME);

			// 如果当前是前摄，切换回后摄
			if(camera_gvar.camera_switch==1)
			{
				camera_gvar.camera_switch = 0;
				printf("##camera_gvar.camera_switch =%d \n\r",camera_gvar.camera_switch);
				dvp_frontback_exchange();
			}
			break;

	

			// case KEY_IPF_SWITCH:
			// if(camera_gvar.specialeffects_index<RAHMEN_MAX_NUMS)
			// {
			// 	//vpp_set_ifp_en(vpp_dev,0);
			// 	os_sleep_ms(10);
			// 	get_ifp_addr(ipf_imgSrcTable[camera_gvar.specialeffects_index]);
			// 	//vpp_set_ifp_addr(vpp_dev,(uint32_t)vpp_ifp_addr);
			// 	// vpp_set_ifp_en(vpp_dev,1);
			// 	//ipf_index_num=camera_gvar.specialeffects_index;
			// 	rahmen_open =1;
			// }


			// if(camera_gvar.specialeffects_index<(RAHMEN_MAX_NUMS))
			// 	++camera_gvar.specialeffects_index;
			// else
			// {
			// 		camera_gvar.specialeffects_index=0;
			// 		//vpp_set_ifp_en(vpp_dev,0);
			// 		rahmen_open =0;
			// }
			// ipf_update_flag=1;

			// break;


			// case KEY_WAKEUP:
			// client_send_wakeup_cmd(2);
			// break;

			// case KEY_SLEEPIN:
			// case KEY_POWEROFF:
			// //client_send_sleep_cmd(1);
			// lv_page_select(PAGE_POWEROFF);
			// //bbm_stop_record();
			// break;

			// case KEY_BROWSE:
			// lv_page_select(PAGE_ALBUM);
			// bbm_stop_record();
			// break;

			case AD_PRESS:
			case KEY_CAMERA:   // 拍照键：触发拍照功能
			os_printf("## take photo  AD_PRESS\n");
			// 只有在未录像时才能拍照
			if(rec_open==0)
			{
				#if 1

				/*came界面 拍照按键声音*/
				play_pcmtone(&shottone);
			    /*came界面 拍照按键声音*/


				os_printf("## take photo\n");
				takePhotoAnimationStart();
				#if FLASH_FATFS_ENABLE
				if(get_wechat_takephoto_status()==0)
					flash_take_photo(1);
				#else

				if(camera_gvar.sd_online==0)
				{
					noticeAnimationStart(4);  // 显示SD卡未插入提示
					break;
				}

				/* 拍照按键声音 */
				play_pcmtone(&shottone);
			    /* 拍照按键声音 */


				os_printf("## take photo\n");
				takePhotoAnimationStart();  // 开始拍照动画

				// 执行拍照操作
				if(get_bbm_take_photo_status()==0)
					bbm_take_photo(1);
				#endif  // FLASH_FATFS_ENABLE
				#elif 0  // 旧版拍照代码（已禁用）
				printf("gui_cfg.take_photo_num:%d\r\n",gui_cfg.take_photo_num);

				if(!get_takephoto_thread_status())
				{
					take_photo_thread_init(gui_cfg.photo_w,gui_cfg.photo_h,gui_cfg.take_photo_num);

					takePhotoAnimationStart();
				}
				else
				{
					os_printf("%s err,get_takephoto_thread_status:%d\n",__FUNCTION__,get_takephoto_thread_status());
				}
				#endif
			}
			break;

			case KEY_RECORD:   // 录像键：开始/停止录像
			if(rec_open == 0){  // 开始录像

				if(camera_gvar.sd_online==0)
				{
					noticeAnimationStart(4);
					break;
				}
				printf("rec start\r\n");
				#if 0
				if(gui_cfg.rec_h == gui_cfg.dvp_h){
					jpg_cfg(HG_JPG0_DEVID,VPP_DATA0);
				}
				else{
					scale_from_vpp_to_jpg(scale_dev,(uint32)yuvbuf,gui_cfg.dvp_w,gui_cfg.dvp_h,gui_cfg.rec_w,gui_cfg.rec_h);
					jpg_cfg(HG_JPG0_DEVID,SCALER_DATA);
				}
				photo_msg.out0_h = gui_cfg.rec_h;
				photo_msg.out0_w = gui_cfg.rec_w;
		
			
				start_record_thread(30,16);
				#else
				if(bbm_start_record())
				#endif
				{
					rec_open = 1;
					dv_flash_onoff(rec_open);  //start
					lv_time_reset(&rec_time);
					lv_time_display(ui_RecTimeIconLabel,&rec_time,"#FF0000");
					lv_obj_clear_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN );   /// Flags 
				}
				
			}
			else{
				#if 0
				scale_close(scale_dev);
				send_stop_record_cmd();
				#else
				bbm_stop_record();
				#endif
				
				rec_open = 0;
				lv_time_reset(&rec_time);
				lv_time_display(ui_RecTimeIconLabel,&rec_time,NULL);
				lv_obj_add_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN); 

				dv_flash_onoff(rec_open); //stop

			}
			break;
			default:
			break;
		}
	}
	// 处理点击事件（暂未实现）
	else if(code==LV_EVENT_CLICKED)
	{

	}
}


/*******************************************************************************
 * 函数名称: ui_cameraPage_screen_init
 * 功能描述: 相机页面屏幕初始化函数
 *           创建相机页面的所有UI元素：顶部状态栏、底部状态栏、对话框等
 * 输入参数: 无
 * 返 回 值: 无
 ******************************************************************************/
void ui_cameraPage_screen_init(){
	static lv_style_t cameraPageStyle;  // 相机页面样式

	static lv_style_t debugstyle;

	// 初始化调试样式
	lv_style_init(&debugstyle);
	lv_style_set_text_font(&debugstyle,&lv_font_montserrat_18);

	// 初始化相机页面样式
	lv_style_reset(&cameraPageStyle);
	lv_style_init(&cameraPageStyle);
	lv_style_set_width(&cameraPageStyle, lv_obj_get_width(lv_scr_act()));  // 设置宽度为屏幕宽度
	lv_style_set_height(&cameraPageStyle, lv_obj_get_height(lv_scr_act())); // 设置高度为屏幕高度
	//lv_style_set_bg_color(&cameraPageStyle, lv_color_hex(0x040404));
	lv_style_set_bg_color(&cameraPageStyle, lv_color_hex(0x000000));  // 黑色背景
	//lv_style_set_bg_opa(&cameraPageStyle, 0);
	lv_style_set_shadow_color(&cameraPageStyle, lv_color_make(0x00, 0x00, 0x00));  // 阴影颜色
	lv_style_set_border_width(&cameraPageStyle, 0);  // 无边框
	lv_style_set_radius(&cameraPageStyle,0);  // 圆角为0
	// lv_style_set_outline_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_pad_all(&cameraPageStyle, 0);  // 无内边距
	lv_style_set_pad_gap(&cameraPageStyle,0);   // 无间隙


	// 创建相机页面主对象
	ui_cameraPage = lv_obj_create(lv_scr_act());

	lv_obj_clear_flag( ui_cameraPage, LV_OBJ_FLAG_SCROLLABLE );    /// 禁用滚动
	curPage_obj = ui_cameraPage;
	lv_obj_add_style(ui_cameraPage, &cameraPageStyle, 0);
	lv_obj_set_style_text_font(ui_cameraPage, &ui_font_alimamaShuHei16, 0);

	//if(get_wifi_connect_flag())
	//	lv_obj_set_style_bg_opa(ui_cameraPage, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	//else
	lv_obj_set_style_bg_opa(ui_cameraPage, 255, LV_PART_MAIN| LV_STATE_DEFAULT);

	// 注册事件回调
	lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);





	// 创建顶部状态栏（显示SD卡、电池、相机模式图标等）
	ui_camTopBar = lv_obj_create(ui_cameraPage);
	lv_obj_set_width( ui_camTopBar, lv_pct(100));  // 宽度100%
	lv_obj_set_height( ui_camTopBar, lv_pct(12));   // 高度12%
	lv_obj_set_align( ui_camTopBar, LV_ALIGN_TOP_MID );  // 顶部居中对齐
	lv_obj_clear_flag( ui_camTopBar, LV_OBJ_FLAG_SCROLLABLE );    /// 禁用滚动
	lv_obj_set_style_radius(ui_camTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 圆角为0
	lv_obj_set_style_bg_color(ui_camTopBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT );  // 黑色背景
	lv_obj_set_style_bg_opa(ui_camTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景透明
	lv_obj_set_style_border_width(ui_camTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_camTopBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_camTopBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_camTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_camTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);


#if 1
	// 创建SD卡图标
	ui_csdIconImg = lv_img_create(ui_camTopBar);
	lv_img_set_src(ui_csdIconImg, &iconSdc);  // 设置SD卡图标
	lv_obj_set_width( ui_csdIconImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_csdIconImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_x( ui_csdIconImg, -32 );
	lv_obj_set_y( ui_csdIconImg, 0 );
	lv_obj_set_align( ui_csdIconImg, LV_ALIGN_RIGHT_MID );  // 右侧显示
	lv_obj_add_flag( ui_csdIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_csdIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags

	// 根据SD卡状态显示/隐藏图标
	if(camera_gvar.sd_online)
		lv_obj_clear_flag(ui_csdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags
	else
		lv_obj_add_flag(ui_csdIconImg, LV_OBJ_FLAG_HIDDEN);
#endif

#if 1
	// 创建录像指示图标（录像时显示）
	ui_DvIconImg = lv_img_create(ui_camTopBar);
	lv_img_set_src(ui_DvIconImg, &iconDv_r);  // 红色录像指示灯图标
	lv_obj_set_width( ui_DvIconImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_DvIconImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_align(ui_DvIconImg, LV_ALIGN_TOP_MID, 0, 0);  // 顶部居中

	lv_obj_add_flag( ui_DvIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_DvIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags

	lv_obj_add_flag(ui_DvIconImg, LV_OBJ_FLAG_HIDDEN);  // 初始隐藏
#endif

#if 0
	// SD卡状态标签（已禁用）
	ui_cSdStaLabel = lv_label_create(ui_csdIconImg);
	lv_obj_set_width( ui_cSdStaLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_cSdStaLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_cSdStaLabel, LV_ALIGN_CENTER );
	lv_label_set_text(ui_cSdStaLabel,LV_SYMBOL_OK);//""
	lv_obj_set_style_text_color(ui_cSdStaLabel, lv_color_hex(0x05F80A), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_cSdStaLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_cSdStaLabel, &lv_font_montserrat_14, LV_PART_MAIN| LV_STATE_DEFAULT);
#endif

#if 1
	// 创建相机模式图标（拍照/录像模式指示）
	ui_camIconImg = lv_img_create(ui_camTopBar);
	lv_img_set_src(ui_camIconImg, &iconFlagPhoto);  // 拍照模式图标
	lv_obj_set_width( ui_camIconImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_camIconImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_add_flag( ui_camIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_camIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
#endif

#if 1
	// 创建电池图标（显示当前电量）
	ui_camBatImg = lv_img_create(ui_camTopBar);
	lv_img_set_src(ui_camBatImg, ui_imgset_iconBat[get_batlevel()]);
	lv_obj_set_align(ui_camBatImg, LV_ALIGN_RIGHT_MID);
	lv_obj_set_pos(ui_camBatImg, -5, 0);
	lv_obj_add_flag(ui_camBatImg, LV_OBJ_FLAG_ADV_HITTEST);
	lv_obj_clear_flag(ui_camBatImg, LV_OBJ_FLAG_SCROLLABLE);
#else
	ui_cBatIconLabel = lv_label_create(ui_camTopBar);
	lv_obj_set_width( ui_cBatIconLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_cBatIconLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_cBatIconLabel, LV_ALIGN_TOP_RIGHT );
	lv_label_set_text(ui_cBatIconLabel,LV_SYMBOL_BATTERY_1);//""
	lv_obj_set_style_text_color(ui_cBatIconLabel, lv_color_hex(0x4AA1FF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_cBatIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_cBatIconLabel, &lv_font_montserrat_22, LV_PART_MAIN| LV_STATE_DEFAULT);
#endif

	// 创建打印机图标（打印功能指示）
	ui_camPrinterFlag = lv_img_create(ui_camTopBar);
	lv_img_set_src(ui_camPrinterFlag, &iconPrinter);  // 打印机图标
	lv_obj_set_width( ui_camPrinterFlag, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_camPrinterFlag, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_x( ui_camPrinterFlag, -64 );  // 向左偏移64像素
	lv_obj_set_y( ui_camPrinterFlag, 0 );
	lv_obj_set_align( ui_camPrinterFlag, LV_ALIGN_RIGHT_MID );  // 右侧对齐
	lv_obj_add_flag( ui_camPrinterFlag, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_camPrinterFlag, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_add_flag( ui_camPrinterFlag, LV_OBJ_FLAG_HIDDEN );   /// 初始隐藏
	camera_gvar.printer_flag =0;  // 初始化打印机标志为0

	// 创建底部状态栏（显示录像时间等）
	ui_camBtmBar = lv_obj_create(ui_cameraPage);
	lv_obj_set_width( ui_camBtmBar, lv_pct(100));  // 宽度100%
	lv_obj_set_height( ui_camBtmBar, lv_pct(12));   // 高度12%
	lv_obj_set_align( ui_camBtmBar, LV_ALIGN_BOTTOM_MID );  // 底部居中对齐
	lv_obj_clear_flag( ui_camBtmBar, LV_OBJ_FLAG_SCROLLABLE );    /// 禁用滚动
	lv_obj_set_style_radius(ui_camBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 圆角为0
	lv_obj_set_style_bg_color(ui_camBtmBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT );  // 黑色背景
	lv_obj_set_style_bg_opa(ui_camBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 背景透明
	lv_obj_set_style_border_width(ui_camBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_camBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_camBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_camBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_camBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);

#if 0
	// 时间显示标签（已禁用）
	ui_cTimeIconLabel = lv_label_create(ui_camBtmBar);
	lv_obj_set_width( ui_cTimeIconLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_cTimeIconLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_cTimeIconLabel, LV_ALIGN_BOTTOM_LEFT );
	//lv_label_set_text(ui_cTimeIconLabel,"2023/11/30 14:59:48");
	lv_obj_set_style_text_color(ui_cTimeIconLabel, lv_color_hex(0xF8D00B), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_cTimeIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_cTimeIconLabel, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_clock_display(ui_cTimeIconLabel,&sw_rtc,NULL);

#endif

	// 创建录像时间标签（录像时显示）
	ui_RecTimeIconLabel = lv_label_create(ui_camBtmBar);
	lv_obj_set_width( ui_RecTimeIconLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_RecTimeIconLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_RecTimeIconLabel,  LV_ALIGN_TOP_MID );  // 顶部居中
	lv_label_set_text(ui_RecTimeIconLabel,"00:00:00");  // 初始时间
	lv_obj_set_style_text_color(ui_RecTimeIconLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色文字
	lv_obj_set_style_text_opa(ui_RecTimeIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_RecTimeIconLabel, &lv_font_montserrat_20, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_recolor(ui_RecTimeIconLabel,true);  // 允许重新着色

	lv_obj_add_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN);  // 初始隐藏



	// ui_photoQualityLabel = lv_label_create(ui_camBtmBar);
	// lv_obj_set_width( ui_photoQualityLabel, LV_SIZE_CONTENT);  /// 1
	// lv_obj_set_height( ui_photoQualityLabel, LV_SIZE_CONTENT);   /// 1
	// lv_obj_set_align( ui_photoQualityLabel, LV_ALIGN_BOTTOM_RIGHT );
	// lv_label_set_text(ui_photoQualityLabel,"1M");
	// lv_obj_set_style_text_color(ui_photoQualityLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	// lv_obj_set_style_text_opa(ui_photoQualityLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_text_font(ui_photoQualityLabel, &lv_font_montserrat_20, LV_PART_MAIN| LV_STATE_DEFAULT);

	//lv_obj_add_event_cb(ui_cameraPage, ui_event_cameraPage, LV_EVENT_ALL, NULL);
	// ui_focusBtn = lv_imgbtn_create(ui_cameraPage);  // 聚焦按钮（已禁用）
	// lv_imgbtn_set_src(ui_focusBtn, LV_IMGBTN_STATE_RELEASED, NULL, &iconFocus, NULL);
	// lv_imgbtn_set_src(ui_focusBtn, LV_IMGBTN_STATE_PRESSED, NULL, &iconFocusP, NULL);
	// lv_obj_set_width( ui_focusBtn, 168);
	// lv_obj_set_height( ui_focusBtn, 128);
	// lv_obj_set_align( ui_focusBtn, LV_ALIGN_CENTER );


	// 创建聚焦图标（拍照时显示）
	ui_focusImg = lv_img_create(ui_cameraPage);
	lv_img_set_src(ui_focusImg, ui_imgset_iconFocus[0]);
	lv_obj_set_width( ui_focusImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_focusImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_add_flag( ui_focusImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_focusImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_align( ui_focusImg, LV_ALIGN_CENTER );  // 居中显示

	lv_obj_add_flag( ui_focusImg, LV_OBJ_FLAG_HIDDEN );   /// 初始隐藏


	#if 1  // 提示对话框
	// 创建提示对话框面板（显示错误提示等）
	ui_dialogPanel = lv_obj_create(ui_cameraPage);
	lv_obj_set_width( ui_dialogPanel, 160);  // 宽度160
	lv_obj_set_height( ui_dialogPanel, 120);  // 高度120
	lv_obj_set_align( ui_dialogPanel, LV_ALIGN_CENTER );  // 居中显示
	// lv_obj_set_flex_flow(ui_dialogPanel,LV_FLEX_FLOW_COLUMN_WRAP);
	// lv_obj_set_flex_align(ui_dialogPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_clear_flag( ui_dialogPanel, LV_OBJ_FLAG_SCROLLABLE );    /// 禁用滚动
	lv_obj_set_style_bg_color(ui_dialogPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );  // 白色背景
	lv_obj_set_style_bg_opa(ui_dialogPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 不透明
	lv_obj_set_style_border_width(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 无边框
	lv_obj_set_style_pad_left(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_row(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_column(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_add_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   /// 初始隐藏
	lv_obj_set_style_text_font(ui_dialogPanel, &alifangyuan16, 0);


	// 对话框标题
	lv_obj_t * ui_dialogTitle = lv_label_create(ui_dialogPanel);
	lv_obj_set_width( ui_dialogTitle, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogTitle, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogTitle, LV_ALIGN_TOP_LEFT );  // 左上对齐
	lv_obj_set_style_text_color(ui_dialogTitle, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色文字
	lv_obj_set_style_text_opa(ui_dialogTitle, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	//lv_obj_set_style_text_font(ui_dialogTitle, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_text(ui_dialogTitle,"提醒:");  // 标题文本

	// 对话框内容
	ui_dialogContent = lv_label_create(ui_dialogPanel);
	lv_obj_set_width( ui_dialogContent, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogContent, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogContent, LV_ALIGN_CENTER );  // 居中对齐
	lv_obj_set_style_text_color(ui_dialogContent, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );  // 灰色文字
	lv_obj_set_style_text_opa(ui_dialogContent, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_recolor(ui_dialogContent, 1);  // 允许重新着色
	lv_label_set_text(ui_dialogContent,"请插入#ff0088 存储卡#");  // 提示内容（支持颜色标记）

	#if 0  // 对话框按钮（已禁用）
    lv_obj_t *btn_cancel = lv_btn_create(ui_dialogPanel);  // 取消按钮
    lv_obj_set_size(btn_cancel, 36, 26);
	lv_obj_set_align( btn_cancel, LV_ALIGN_BOTTOM_LEFT );

	lv_obj_t *label_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(label_cancel, "取消");
	lv_obj_set_align( label_cancel, LV_ALIGN_CENTER );

    lv_obj_t *btn_confirm = lv_btn_create(ui_dialogPanel);  // 确认按钮
    lv_obj_set_size(btn_confirm, 36, 26);
	lv_obj_set_align( btn_confirm, LV_ALIGN_BOTTOM_RIGHT );

    lv_obj_t *label_confirm = lv_label_create(btn_confirm);
    lv_label_set_text(label_confirm, "继续");
	lv_obj_set_align( label_confirm, LV_ALIGN_CENTER );
	#endif

	#endif

}

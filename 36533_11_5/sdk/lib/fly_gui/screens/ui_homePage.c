#include "sys_config.h"
#include "tx_platform.h"
#include "list.h"
#include "dev.h"
#include "typesdef.h"
#include "devid.h"
#include "osal/irq.h"
#include "osal/string.h"
#include "dev/scale/hgscale.h"
#include "osal/semaphore.h"
#include "openDML.h"
#include "osal/mutex.h"
#include "custom_mem/custom_mem.h"
#include "lib/lcd/lcd.h"
#include "keyScan.h"
#include "../lvgl.h"
#include "ui_language.h"
#include "fly_demo.h"

void ui_event_homePage(lv_event_t *e)
{

	lv_event_code_t event_code = lv_event_get_code(e);
	lv_obj_t *target = lv_event_get_target(e);
	uint32_t *key_val = (uint32_t *)e->param;

	// 处理按键事件
	if (event_code == USER_KEY_EVENT)
	{
		switch (*key_val)
		{
		case AD_LEFT:
		case AD_UP:
			printf("AD_UP \n");
			if (camera_gvar.pagebtn_index > 0)
				--camera_gvar.pagebtn_index;
			else
				camera_gvar.pagebtn_index = 3;
			printf("## up camera_gvar.pagebtn_index=%d \n", camera_gvar.pagebtn_index);
			camera_gvar.immediately_reflash_flag = 1;
			break;

		case AD_RIGHT:

		case AD_DOWN:
			printf("AD_DOWN \n");
			if (camera_gvar.pagebtn_index < 3)
				++camera_gvar.pagebtn_index;
			else
				camera_gvar.pagebtn_index = 0;

			camera_gvar.immediately_reflash_flag = 1;
			printf("##down  camera_gvar.pagebtn_index=%d \n", camera_gvar.pagebtn_index);
			break;

		case AD_PRESS:
			// printf("AD_PRESS \n");
			// 根据pagebtn_index跳转到对应页面
			if(camera_gvar.pagebtn_index == 0)
				lv_page_select(PAGE_INTERCOM);
			else if(camera_gvar.pagebtn_index == 1)
				lv_page_select(PAGE_CAMERA);
			else if(camera_gvar.pagebtn_index == 2)
				lv_page_select(PAGE_ALBUM);
			else if(camera_gvar.pagebtn_index == 3)
				lv_page_select(PAGE_SETTING);
			break;

		case KEY_POWEROFF:
			lv_page_select(PAGE_POWEROFF);
			break;

		default:
			break;
		}
	}
	// 处理点击事件 - 当用户点击按钮时
	else if (event_code == LV_EVENT_CLICKED)
	{
		// 检查点击的是哪个按钮
		if (target == intercomPage_btn)
		{
			camera_gvar.pagebtn_index = 0;
			lv_page_select(PAGE_INTERCOM);
		}
		else if (target == cameraPage_btn)
		{
			camera_gvar.pagebtn_index = 1;
			lv_page_select(PAGE_CAMERA);
		}
		else if (target == albumPage_btn)
		{
			camera_gvar.pagebtn_index = 2;
			lv_page_select(PAGE_ALBUM);
		}
		else if (target == albumPage_9_flash_btn)
		{
			camera_gvar.pagebtn_index = 3;
			lv_page_select(PAGE_ALBUM_9);  // 跳转到九宫格相册页面
		}
		else if (target == settPage_btn)
		{
			camera_gvar.pagebtn_index = 3;
			lv_page_select(PAGE_SETTING);
		}
	}
}

// intercom_bglogo

void ui_homePage_screen_init()
{
	static lv_style_t menuPanelStyle;
	static lv_style_t pageBtnStyle;
	static lv_style_t btnImgStyle;
	static lv_style_t btnTextStyle;

	home_group = lv_group_create();
	lv_indev_set_group(indev_keypad, home_group);
	group_cur = home_group;

	/****init  page  style***/
	lv_style_reset(&menuPanelStyle);
	lv_style_init(&menuPanelStyle);
	lv_style_set_width(&menuPanelStyle, lv_obj_get_width(lv_scr_act()));
	lv_style_set_height(&menuPanelStyle, lv_obj_get_height(lv_scr_act()));
	lv_style_set_bg_color(&menuPanelStyle, lv_color_hex(0x000000)); // 0x101018

	// lv_style_set_bg_opa(&menuPanelStyle, 255);
	lv_style_set_shadow_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_width(&menuPanelStyle, 0);
	lv_style_set_radius(&menuPanelStyle, 0);
	lv_style_set_pad_all(&menuPanelStyle, 0);
	lv_style_set_pad_gap(&menuPanelStyle, 0);
	// 移除pad_top，让topBar能直接对齐到顶部

	/****init  page_btn  style***/
	lv_style_init(&pageBtnStyle);
	lv_style_set_width(&pageBtnStyle, 92);
	lv_style_set_height(&pageBtnStyle, 110);
	lv_style_set_bg_color(&pageBtnStyle, lv_color_hex(0x101018));
	lv_style_set_bg_opa(&pageBtnStyle, LV_OPA_TRANSP);  // 完全透明，去除白色背景
	lv_style_set_shadow_color(&pageBtnStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&pageBtnStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&pageBtnStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_opa(&pageBtnStyle, LV_OPA_TRANSP);  // 轮廓透明
	lv_style_set_outline_width(&pageBtnStyle, 0);
	lv_style_set_border_width(&pageBtnStyle, 0);
	lv_style_set_pad_all(&pageBtnStyle, 0);
	lv_style_set_pad_gap(&pageBtnStyle, 0);
	lv_style_set_radius(&pageBtnStyle, 15);  // 设置圆角半径为15
	/****init  btn_img  style***/
	lv_style_init(&btnImgStyle);
	lv_style_set_width(&btnImgStyle, 92);
	lv_style_set_height(&btnImgStyle, 96);
	lv_style_set_bg_color(&btnImgStyle, lv_color_hex(0x000000));
	lv_style_set_bg_opa(&btnImgStyle, LV_OPA_TRANSP);  // 完全透明，去除白色边框
	lv_style_set_shadow_color(&btnImgStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_color(&btnImgStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_color(&btnImgStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_outline_opa(&btnImgStyle, LV_OPA_TRANSP);  // 轮廓透明
	lv_style_set_outline_width(&btnImgStyle, 0);
	lv_style_set_border_width(&btnImgStyle, 0);

	/****init  btn_text  style***/
	lv_style_init(&btnTextStyle);
	// lv_style_set_width(&btnTextStyle, LV_SIZE_CONTENT);
	// lv_style_set_height(&btnTextStyle, LV_SIZE_CONTENT);
	lv_style_set_text_color(&btnTextStyle, lv_color_hex(0x808080));

	/*-----------home page---------------*/
	ui_homePage = lv_obj_create(lv_scr_act());

	lv_obj_clear_flag(ui_homePage, LV_OBJ_FLAG_SCROLLABLE); /// Flags
	lv_obj_add_style(ui_homePage, &menuPanelStyle, 0);
	lv_obj_set_style_text_font(ui_homePage, &alifangyuan16, 0);
	// 移除flex布局，改为手动定位
	// lv_obj_set_flex_flow(ui_homePage, LV_FLEX_FLOW_ROW_WRAP);
	// lv_obj_set_flex_align(ui_homePage, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	curPage_obj = ui_homePage;
	lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);

	// 创建主页面顶部状态栏
	ui_homeTopBar = lv_obj_create(ui_homePage);
	lv_obj_set_width(ui_homeTopBar, lv_pct(100));
	lv_obj_set_height(ui_homeTopBar, lv_pct(12));
	lv_obj_set_align(ui_homeTopBar, LV_ALIGN_TOP_MID);
	lv_obj_clear_flag(ui_homeTopBar, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_set_style_radius(ui_homeTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_bg_color(ui_homeTopBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_bg_opa(ui_homeTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_homeTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_homeTopBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_homeTopBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_homeTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_homeTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

	// 创建电量图标控件
	ui_homeBatImg = lv_img_create(ui_homeTopBar);
	lv_img_set_src(ui_homeBatImg, ui_imgset_iconBat[get_batlevel()]);
	lv_obj_set_align(ui_homeBatImg, LV_ALIGN_RIGHT_MID);
	lv_obj_set_pos(ui_homeBatImg, -5, 0);

	// 创建WiFi信号控件
	ui_homeSignalPanel = lv_obj_create(ui_homeTopBar);
	lv_obj_set_width(ui_homeSignalPanel, 32);
	lv_obj_set_height(ui_homeSignalPanel, 22);
	lv_obj_set_align(ui_homeSignalPanel, LV_ALIGN_RIGHT_MID); // 右对齐
	lv_obj_set_pos(ui_homeSignalPanel, -45, 0); // 向左偏移，在电池图标左边
	lv_obj_set_flex_flow(ui_homeSignalPanel, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(ui_homeSignalPanel, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
	lv_obj_clear_flag(ui_homeSignalPanel, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_set_style_radius(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_bg_color(ui_homeSignalPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_bg_opa(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_column(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	lv_obj_set_style_pad_row(ui_homeSignalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

	// 创建4个信号强度等级条
	for (uint8_t i = 0; i < 4; i++)
	{
		ui_homeSignalLevels[i] = lv_obj_create(ui_homeSignalPanel);
		lv_obj_set_width(ui_homeSignalLevels[i], 4);
		lv_obj_set_height(ui_homeSignalLevels[i], (20 - 3 * (4 - i)));
		lv_obj_set_align(ui_homeSignalLevels[i], LV_ALIGN_CENTER);
		lv_obj_clear_flag(ui_homeSignalLevels[i], LV_OBJ_FLAG_SCROLLABLE);
		lv_obj_set_style_radius(ui_homeSignalLevels[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
		lv_obj_set_style_bg_color(ui_homeSignalLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT);
		lv_obj_set_style_bg_opa(ui_homeSignalLevels[i], 255, LV_PART_MAIN | LV_STATE_DEFAULT);
		lv_obj_set_style_border_width(ui_homeSignalLevels[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
	}

	// 计算按钮居中位置
	int32_t screen_w = lv_obj_get_width(lv_scr_act());
	int32_t screen_h = lv_obj_get_height(lv_scr_act());
	int32_t btn_w = 92;  // 按钮宽度
	int32_t btn_h = 110; // 按钮高度
	int32_t gap = 3;     // 按钮间距（减小到4，让按钮更集中）
	int32_t row_gap = 10; // 行间距

	// 第一行和第二行的起始y坐标
	int32_t row1_y = 60;  // 第一行，避开topBar
	int32_t row2_y = row1_y + btn_h + row_gap; // 第二行

	// 计算居中的x坐标（每行2个按钮）
	int32_t row_width = btn_w + gap + btn_w; // 一行总宽度
	int32_t start_x = (screen_w - row_width) / 2; // 居中起始x坐标

	/**ui_intercomBtn (第一行左边)**/
	lv_obj_t *ui_intercomBtn = lv_obj_create(ui_homePage);
	lv_obj_clear_flag(ui_intercomBtn, LV_OBJ_FLAG_SCROLLABLE); /// Flags
	lv_obj_set_pos(ui_intercomBtn, start_x, row1_y);
	lv_obj_add_style(ui_intercomBtn, &pageBtnStyle, 0);

	lv_obj_t *ui_intercomImg = lv_obj_create(ui_intercomBtn);
	lv_obj_set_pos(ui_intercomImg, 0, 0);
	lv_obj_set_size(ui_intercomImg, 92, 96);
	lv_obj_add_style(ui_intercomImg, &btnImgStyle, 0);
	lv_obj_set_style_bg_img_src(ui_intercomImg, ui_imgset_iconHomeintercom[0], LV_PART_MAIN | LV_STATE_DEFAULT);

	lv_obj_t *ui_intercomText = lv_label_create(ui_intercomBtn);
	lv_obj_set_pos(ui_intercomText, 0, 90); // 定位到图标下方
	lv_obj_set_size(ui_intercomText, 92, 20);
	lv_obj_set_align(ui_intercomText, LV_ALIGN_TOP_MID);
	lv_obj_set_style_text_align(ui_intercomText, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(ui_intercomText, &btnTextStyle, 0);
	lv_label_set_text(ui_intercomText, (const char *)ui_language_switch[camSetParam.languageType][INTERCOM_STR]);

	intercomPage_btn = ui_intercomImg;
	lv_obj_add_event_cb(intercomPage_btn, event_handler, LV_EVENT_CLICKED, NULL);
	lv_group_add_obj(home_group, intercomPage_btn);
	user_pagebtn_list[0].pagebtn = intercomPage_btn;
	user_pagebtn_list[0].nimg = ui_imgset_iconHomeintercom[0];
	user_pagebtn_list[0].bimg = ui_imgset_iconHomeintercom[1];

	/**ui_cameraBtn (第一行右边)**/
	lv_obj_t *ui_cameraBtn = lv_obj_create(ui_homePage);
	lv_obj_clear_flag(ui_cameraBtn, LV_OBJ_FLAG_SCROLLABLE); /// Flags
	lv_obj_set_pos(ui_cameraBtn, start_x + btn_w + gap, row1_y);
	lv_obj_add_style(ui_cameraBtn, &pageBtnStyle, 0);

	lv_obj_t *ui_cameraImg = lv_obj_create(ui_cameraBtn);
	lv_obj_set_pos(ui_cameraImg, 0, 0);
	lv_obj_set_size(ui_cameraImg, 92, 96);
	lv_obj_add_style(ui_cameraImg, &btnImgStyle, 0);
	lv_obj_set_style_bg_img_src(ui_cameraImg, ui_imgset_iconHomeCamera[0], LV_PART_MAIN | LV_STATE_DEFAULT);

	lv_obj_t *ui_cameraText = lv_label_create(ui_cameraBtn);
	lv_obj_set_pos(ui_cameraText, 0, 90); // 定位到图标下方
	lv_obj_set_size(ui_cameraText, 92, 20);
	lv_obj_set_align(ui_cameraText, LV_ALIGN_TOP_MID);
	lv_obj_set_style_text_align(ui_cameraText, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(ui_cameraText, &btnTextStyle, 0);
	lv_label_set_text(ui_cameraText, (const char *)ui_language_switch[camSetParam.languageType][TAKEPHOTO_STR]);

	cameraPage_btn = ui_cameraImg;
	lv_obj_add_event_cb(cameraPage_btn, event_handler, LV_EVENT_CLICKED, NULL);
	lv_group_add_obj(home_group, cameraPage_btn);
	user_pagebtn_list[1].pagebtn = cameraPage_btn;
	user_pagebtn_list[1].nimg = ui_imgset_iconHomeCamera[0];
	user_pagebtn_list[1].bimg = ui_imgset_iconHomeCamera[1];

	/**ui_albumBtn_9_flash (第二行左边) - 九宫格相册**/

	lv_obj_t * ui_albumBtn_9_flash = lv_obj_create(ui_homePage);
	lv_obj_clear_flag( ui_albumBtn_9_flash, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_pos(ui_albumBtn_9_flash, start_x, row2_y);  // 设置位置到第二行左边
	lv_obj_add_style(ui_albumBtn_9_flash, &pageBtnStyle, 0);

	lv_obj_t *ui_albumImg_9_flash = lv_obj_create(ui_albumBtn_9_flash);
	lv_obj_set_pos(ui_albumImg_9_flash, 0, 0);
	lv_obj_set_size(ui_albumImg_9_flash, 92, 96);
	lv_obj_add_style(ui_albumImg_9_flash, &btnImgStyle, 0);
	lv_obj_set_style_bg_img_src( ui_albumImg_9_flash, ui_imgset_iconHomePlayer[0], LV_PART_MAIN | LV_STATE_DEFAULT );

	lv_obj_t *ui_albumText_9_flash = lv_label_create(ui_albumBtn_9_flash);
	lv_obj_set_pos(ui_albumText_9_flash, 0, 90);
	lv_obj_set_size(ui_albumText_9_flash, 92, 20);
	lv_obj_set_align(ui_albumText_9_flash, LV_ALIGN_TOP_MID);
	lv_obj_set_style_text_align(ui_albumText_9_flash, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(ui_albumText_9_flash, &btnTextStyle, 0);
	lv_label_set_text(ui_albumText_9_flash, (const char *)ui_language_switch[camSetParam.languageType][PHOTO_STR]);

	albumPage_9_flash_btn = ui_albumImg_9_flash;
	lv_obj_add_event_cb(albumPage_9_flash_btn, event_handler, LV_EVENT_ALL, NULL);
	lv_group_add_obj(home_group, albumPage_9_flash_btn);
	user_pagebtn_list[2].pagebtn = albumPage_9_flash_btn;  // 使用索引2
	user_pagebtn_list[2].nimg = ui_imgset_iconHomePlayer[0];
	user_pagebtn_list[2].bimg = ui_imgset_iconHomePlayer[1];

	/**ui_settingBtn (第二行右边)**/
	lv_obj_t *ui_settingBtn = lv_obj_create(ui_homePage);
	lv_obj_clear_flag(ui_settingBtn, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_set_pos(ui_settingBtn, start_x + btn_w + gap, row2_y);
	lv_obj_add_style(ui_settingBtn, &pageBtnStyle, 0);

	lv_obj_t *ui_settingImg = lv_obj_create(ui_settingBtn);
	lv_obj_set_pos(ui_settingImg, 0, 0);
	lv_obj_set_size(ui_settingImg, 92, 96);
	lv_obj_add_style(ui_settingImg, &btnImgStyle, 0);
	lv_obj_set_style_bg_img_src(ui_settingImg, ui_imgset_iconHomeMenu[0], LV_PART_MAIN | LV_STATE_DEFAULT);

	lv_obj_t *ui_settingText = lv_label_create(ui_settingBtn);
	lv_obj_set_pos(ui_settingText, 0, 90); // 定位到图标下方
	lv_obj_set_size(ui_settingText, 92, 20);
	lv_obj_set_align(ui_settingText, LV_ALIGN_TOP_MID);
	lv_obj_set_style_text_align(ui_settingText, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(ui_settingText, &btnTextStyle, 0);
	lv_label_set_text(ui_settingText, (const char *)ui_language_switch[camSetParam.languageType][SETTING_STR]);

	settPage_btn = ui_settingImg;
	lv_obj_add_event_cb(settPage_btn, event_handler, LV_EVENT_CLICKED, NULL);
	lv_group_add_obj(home_group, settPage_btn);
	user_pagebtn_list[3].pagebtn = settPage_btn;
	user_pagebtn_list[3].nimg = ui_imgset_iconHomeMenu[0];
	user_pagebtn_list[3].bimg = ui_imgset_iconHomeMenu[1];

	camera_gvar.immediately_reflash_flag = 1;

}
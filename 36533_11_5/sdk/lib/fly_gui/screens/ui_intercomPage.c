#include <stdio.h>
#include "sys_config.h"
#include "typesdef.h"
#include "lib/video/dvp/cmos_sensor/csi.h"
#include "dev.h"
#include "devid.h"
#include "hal/gpio.h"
#include "hal/lcdc.h"
#include "hal/spi.h"
#include "osal/irq.h"
#include "osal/string.h"
#include "dev/vpp/hgvpp.h"
#include "dev/scale/hgscale.h"
#include "dev/jpg/hgjpg.h"
#include "dev/lcdc/hglcdc.h"
#include "osal/semaphore.h"
//#include "lib/sdhost/sdhost.h"
#include "lib/lcd/lcd.h"
#include "lib/lcd/gui.h"
#include "dev/vpp/hgvpp.h"
#include "dev/csi/hgdvp.h"
#include "lib/video/dvp/jpeg/jpg.h"
#include "hal/dma.h"
#include "lv_demo_widgets.h"
#include "openDML.h"
#include "osal/mutex.h"
#include "avidemux.h"
#include "playback/playback.h"
#include "lib/vef/video_ef.h"
#include "vpp_ipf_src.h"
#include "lib/umac/ieee80211.h"

#include "keyScan.h"
#include "../lvgl.h"
#include "../lvgl/lvgl.h"
#include "ui_language.h"
#include "fly_demo.h"
#include "clock_app.h"
#include "syscfg.h"
#include "sonic_process.h"
#include "magic_sound.h"
#include "vpp_ipf_src.h"

// ============================================================================
// 全局变量声明和外部引用
// ============================================================================

// 外部变量引用
extern volatile uint8_t bbm_displaydecode_run;  // 视频解码运行标志
extern Vpp_stream photo_msg;                     // 照片流信息
extern lcd_msg lcd_info;                         // LCD消息信息
extern volatile vf_cblk g_vf_cblk;              // 视频帧控制块
extern gui_msg gui_cfg;                          // GUI配置信息

extern volatile uint8_t itp_finish;              // 图像处理完成标志
extern uint32_t get_takephoto_thread_status();    // 获取拍照线程状态
extern uint8_t get_bbm_take_photo_status(void);    // 获取拍照状态
extern void bbm_take_photo(uint8_t num);          // 拍照函数
extern int bbm_start_record(void);                // 开始录像
extern void bbm_stop_record(void);                 // 停止录像
extern void client_send_wakeup_cmd(uint8_t cnt);  // 发送唤醒命令
extern void client_send_sleep_cmd(uint8_t cnt);   // 发送休眠命令

// 全局变量
uint8_t sundtype = 0;      // 魔音类型（0-5：原声/男声/女声/小孩/怪兽/电音）
uint8_t cur_volumeSet = 0;  // 当前音量设置

// ============================================================================
// 确认对话框组件（通用UI组件）
// ============================================================================

/**
 * @brief 创建确认对话框（通用组件）
 * @param parent 父对象（通常是屏幕或页面）
 * @param message 对话框显示的消息文本
 * @param confirm_cb 确认按钮回调函数
 * @param cancel_cb 取消按钮回调函数
 * @param group 输入设备组（用于按键导航）
 *
 * 功能说明：
 *   - 创建一个模态对话框，包含"确定"和"取消"两个按钮
 *   - 对话框居中显示，带有半透明黑色背景遮罩
 *   - 对话框宽度为父对象的60%，自适应屏幕大小
 *   - 确认按钮为红色，取消按钮为灰色
 *   - 支持键盘导航（需要传入有效的输入组）
 *
 * 使用场景：
 *   - 退出对讲时确认
 *   - 恢复出厂设置确认
 *   - 其他需要用户确认的操作
 */
void create_confirm_dialog(lv_obj_t *parent, const char *message, lv_event_cb_t confirm_cb, lv_event_cb_t cancel_cb, lv_group_t *group)
{
    printf("【对话框】步骤1: 开始创建背景遮罩\n");

    /* -------------------- 1. 通用背景遮罩 -------------------- */
    lv_obj_t *bg = lv_obj_create(parent);
    if(bg == NULL) {
        printf("【对话框】错误：背景遮罩创建失败！\n");
        return;
    }
    printf("【对话框】背景遮罩创建成功: %p\n", (void *)bg);

    lv_obj_set_size(bg, lv_pct(100), lv_pct(100));  // 占满父对象（屏幕）
    lv_obj_set_style_bg_color(bg, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(bg, LV_OPA_50, 0);       // 半透明黑色（50%不透明度）
    lv_obj_clear_flag(bg, LV_OBJ_FLAG_SCROLLABLE);  // 禁止滚动
    lv_obj_add_flag(bg, LV_OBJ_FLAG_CLICKABLE);      // 确保背景可以捕获点击事件

    printf("【对话框】步骤2: 开始创建对话框容器\n");
    /* -------------------- 2. 对话框容器（自适应布局） -------------------- */
    lv_obj_t *dialog = lv_obj_create(bg);
    if(dialog == NULL) {
        printf("【对话框】错误：对话框容器创建失败！\n");
        return;
    }
    printf("【对话框】对话框容器创建成功: %p\n", (void *)dialog);

    lv_obj_set_width(dialog, lv_pct(60));  // 父对象宽度的60%（自适应屏幕）
    lv_obj_center(dialog);                 // 居中显示
    lv_obj_set_style_bg_color(dialog, lv_color_white(), 0);
    lv_obj_set_style_radius(dialog, 10, 0);
    lv_obj_clear_flag(dialog, LV_OBJ_FLAG_SCROLLABLE);

    printf("【对话框】步骤3: 开始创建消息标签\n");
    /* -------------------- 3. 消息文本（使用项目字体） -------------------- */
    lv_obj_t *msg = lv_label_create(dialog);
    if(msg == NULL) {
        printf("【对话框】错误：消息标签创建失败！\n");
        return;
    }
    printf("【对话框】消息标签创建成功: %p\n", (void *)msg);

    printf("【对话框】步骤3.1: 设置消息文本\n");
    lv_label_set_text(msg, message);  // 使用传入的消息文本

    printf("【对话框】步骤3.2: 设置消息字体\n");
    // 使用项目中定义的字体 alifangyuan16（在 fly_demo.h 中声明）
    lv_obj_set_style_text_font(msg, &alifangyuan16, 0);

    printf("【对话框】步骤3.3: 设置消息颜色\n");
    lv_obj_set_style_text_color(msg, lv_color_hex(0x333333), 0);

    printf("【对话框】步骤3.4: 设置消息对齐\n");
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);  // 居中对齐

    printf("【对话框】步骤3.5: 设置消息位置\n");
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, 15);  // 顶部留白15px，居中对齐

    printf("【对话框】步骤4: 开始创建按钮容器\n");
    /* -------------------- 4. 按钮容器（弹性布局） -------------------- */
    lv_obj_t *btn_cont = lv_obj_create(dialog);
    if(btn_cont == NULL) {
        printf("【对话框】错误：按钮容器创建失败！\n");
        return;
    }
    printf("【对话框】按钮容器创建成功: %p\n", (void *)btn_cont);

    lv_obj_set_size(btn_cont, lv_pct(90), LV_SIZE_CONTENT);  // 对话框宽度的90%
    lv_obj_set_layout(btn_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_ROW);  // 水平排列
    lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_SPACE_EVENLY,  // 按钮等间距
                         LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(btn_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, 20);  // 底部留白20px

    printf("【对话框】步骤5: 开始创建取消按钮\n");
    /* -------------------- 5. 取消按钮（通用样式） -------------------- */
    lv_obj_t *btn_cancel = lv_btn_create(btn_cont);
    if(btn_cancel == NULL) {
        printf("【对话框】错误：取消按钮创建失败！\n");
        return;
    }
    printf("【对话框】取消按钮创建成功: %p\n", (void *)btn_cancel);

    lv_obj_set_size(btn_cancel, lv_pct(45), 40);  // 按钮容器宽度的45%
    lv_obj_set_style_border_color(btn_cancel, lv_color_hex(0xD9D9D9), 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 4, 0);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_white(), 0);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(0xF5F5F5), LV_PART_MAIN | LV_STATE_PRESSED);  // 按下反馈
    lv_obj_add_event_cb(btn_cancel, cancel_cb, LV_EVENT_CLICKED, dialog);  // 传递对话框对象给回调

    lv_obj_t *label_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(label_cancel, "取消");
    lv_obj_set_style_text_font(label_cancel, &alifangyuan16, 0);
    lv_obj_set_style_text_color(label_cancel, lv_color_hex(0x666666), 0);
    lv_obj_center(label_cancel);

    // 将取消按钮添加到输入组，使其可以接收按键事件
    if(group != NULL) {
        lv_group_add_obj(group, btn_cancel);
        printf("【对话框】取消按钮已添加到输入组\n");
    }

    printf("【对话框】步骤6: 开始创建确认按钮\n");
    /* -------------------- 6. 确认按钮（强调样式） -------------------- */
    lv_obj_t *btn_confirm = lv_btn_create(btn_cont);
    if(btn_confirm == NULL) {
        printf("【对话框】错误：确认按钮创建失败！\n");
        return;
    }
    printf("【对话框】确认按钮创建成功: %p\n", (void *)btn_confirm);

    lv_obj_set_size(btn_confirm, lv_pct(45), 40);
    lv_obj_set_style_bg_color(btn_confirm, lv_color_hex(0xFF4D4F), 0);  // 红色（警告色）
    lv_obj_set_style_bg_color(btn_confirm, lv_color_hex(0xCC3D3F), LV_PART_MAIN | LV_STATE_PRESSED);  // 按下反馈
    lv_obj_set_style_radius(btn_confirm, 4, 0);
    lv_obj_add_event_cb(btn_confirm, confirm_cb, LV_EVENT_CLICKED, dialog);

    lv_obj_t *label_confirm = lv_label_create(btn_confirm);
    lv_label_set_text(label_confirm, "确定");
    lv_obj_set_style_text_font(label_confirm, &alifangyuan16, 0);
    lv_obj_set_style_text_color(label_confirm, lv_color_white(), 0);
    lv_obj_center(label_confirm);

    // 将确认按钮添加到输入组，使其可以接收按键事件
    if(group != NULL) {
        lv_group_add_obj(group, btn_confirm);
        printf("【对话框】确认按钮已添加到输入组\n");

        // 暂时注释掉自动焦点设置，避免触发点击事件
        // lv_group_focus_obj(btn_cancel);
        printf("【对话框】注意：未设置默认焦点，需用户手动选择\n");
    }

    printf("【对话框】✅ 对话框创建完成！\n");
}

/**
 * @brief 确认按钮回调函数示例
 * @param e LVGL事件对象
 *
 * 功能：删除对话框及其背景遮罩
 */
static void confirm_event_handler(lv_event_t *e)
{
    lv_obj_t *dialog = lv_event_get_user_data(e);  // 获取对话框对象
    lv_obj_t *bg = lv_obj_get_parent(dialog);         // 获取背景遮罩
    printf("执行退出对讲操作\n");
    lv_obj_del(bg);  // 删除整个对话框及遮罩（子对象会自动删除）
}

/**
 * @brief 取消按钮回调函数示例
 * @param e LVGL事件对象
 *
 * 功能：删除对话框及其背景遮罩
 */
static void cancel_event_handler(lv_event_t *e)
{
    lv_obj_t *dialog = lv_event_get_user_data(e);
    lv_obj_t *bg = lv_obj_get_parent(dialog);
    printf("取消退出操作\n");
    lv_obj_del(bg);
}

/**
 * @brief 示例：显示确认对话框
 *
 * 说明：这个函数展示了如何使用 create_confirm_dialog
 */
void show_dialog_example(void)
{
    create_confirm_dialog(ui_intercomPage, "对讲已连接，是否确定退出？",
                          confirm_event_handler, cancel_event_handler, NULL);
}

// ============================================================================
// LVGL消息框示例（备用方案）
// ============================================================================

/**
 * @brief 消息框事件回调示例
 */
static void event_cb(lv_event_t * e)
{
    lv_obj_t * obj = lv_event_get_current_target(e);
    LV_LOG_USER("Button %s clicked", lv_msgbox_get_active_btn_text(obj));
}

/**
 * @brief LVGL原生消息框示例
 *
 * 说明：这是LVGL提供的消息框组件，作为备用方案
 */
void lv_example_msgbox_1(void)
{
    #if 0
    static const char * btns[] = {"Apply", "Close", ""};
    lv_obj_t * mbox1 = lv_msgbox_create(NULL, "Hello", "This is a message box with two buttons.", btns, true);
    #else
    static const char * btns[] = {"取消", "确定",""};
    lv_obj_t * mbox1 = lv_msgbox_create(NULL, "notice", "是否退出？ ", btns, false);
    #endif

    lv_obj_add_event_cb(mbox1, event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_center(mbox1);
}

// ============================================================================
// 全局变量：屏幕视图切换相关
// ============================================================================

volatile uint8_t p0p1_switch_flag = 0;  // P0/P1显示切换标志（0=P0背景/P1视频，1=P0视频/P1背景）
uint8_t viewSwitch_flag = 1;           // 视图切换标志
uint8_t un_viewSwitch_flag;           // 反向视图切换标志
volatile uint32_t lcd_delay_time = 0;         // LCD延迟时间（用于显示刷新控制）

// ============================================================================
// LCD延迟刷新控制
// ============================================================================

/**
 * @brief 延迟开启LCD显示
 * @param dms 延迟时间单位数（每单位约10ms）
 *
 * 功能说明：
 *   - 设置LCD延迟刷新的时间单位
 *   - 延迟期间LCD不会显示新内容，避免画面撕裂
 *   - 主要用于视频/图片切换时的平滑过渡
 */
void delay_open_lcd_flash(uint8_t dms)
{
    struct lcdc_device *lcd_dev;

    lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);
    //lcdc_video_enable_auto_ks(lcd_dev,1);
    lcd_delay_time = dms;  // 设置延迟时间
    os_sleep_ms(10);
}

/**
 * @brief LCD延迟刷新处理函数（需要在主循环中定期调用）
 *
 * 功能说明：
 *   - 检查延迟时间是否到期
 *   - 到期后启动LCD显示
 *   - 用于实现平滑的显示切换效果
 */
void delay_open_lcd_process(void)
{
    struct lcdc_device *lcd_dev;
    lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);

    if(lcd_delay_time)
    {
        lcd_delay_time--;  // 递减延迟计数器
        printf("## lcd_delay_time ==%d \n", lcd_delay_time);
        if(lcd_delay_time == 0)
            lcdc_set_start_run(lcd_dev);  // 延迟到期，启动LCD显示

            //lcdc_video_enable_auto_ks(lcd_dev,0);
    }
}

// ============================================================================
// 屏幕视图切换功能
// ============================================================================

/**
 * @brief 反向视图切换（用于多画面显示控制）
 * @param p0p1_flag 切换模式标志
 *
 * 功能说明：
 *   支持多种显示模式切换：
 *   - 模式0: P1显示背景图，P0显示视频（画中画）
 *   - 模式1: P0显示背景图，P1显示视频（画中画，镜像）
 *   - 模式2: P0和P1都显示视频（分屏显示）
 *   - 模式3: P0和P1都显示背景图（双画面）
 *
 * 技术细节：
 *   - 控制视频解码器的输出路径（P0或P1）
 *   - 配置缩放器（scale）的输入源
 *   - 管理视频帧缓冲区
 *   - 防止画面撕裂（使用延迟刷新）
 */
void un_view_switch(uint8_t p0p1_flag)
{
    struct lcdc_device *lcd_dev;
    struct vpp_device *vpp_dev;

    lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);
    vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);
    bbm_displaydecode_run = 0;  // 暂停视频解码
    printf("## *** un_view_switch init ****  un_viewSwitch_flag_flag ==%d \r\n", p0p1_flag);

    switch (p0p1_flag)
    {
        case 0 :  // P1显示背景，P0显示视频（画中画模式）
            p0p1_switch_flag = 0;
            os_sleep_ms(10);
            delay_open_lcd_flash(4);  // 设置延迟刷新
            lcd_info.lcd_p0p1_state = 3;
            video_decode_mem = video_decode_config_mem;    // 设置P0视频缓冲区
            video_decode_mem1 = video_decode_config_mem1;
            video_decode_mem2 = video_decode_config_mem2;
            lcdc_set_rotate_p0p1_start_location(lcd_dev, (SCALE_WIDTH-128-2), 6, 0, 0);  // P1窗口位置

            jpg_dec_scale_del();                       // 删除旧的缩放配置
            set_lcd_photo1_config(SCALE_WIDTH, SCALE_HIGH, 0);  // 配置P1为照片显示
            // lcdc_set_video_en(lcd_dev,0);
            jpg_decode_scale_config((uint32_t)video_decode_mem);  // 配置视频解码输出到P0
            set_lcd_photo0_config(96, 128, 0);           // 配置P0显示尺寸（96x128小窗口）
            scale_to_lcd_config();                      // 应用缩放配置

            lcdc_set_video_en(lcd_dev, 1);  // 启用视频背景
            //os_sleep_ms(10);
            bbm_displaydecode_run = 1;     // 恢复视频解码
            break;

        case 1 :  // P0显示背景，P1显示视频（画中画，镜像模式）
            os_sleep_ms(10);
            delay_open_lcd_flash(4);

            //vpp_close(vpp_dev);

            jpg_dec_scale_del();
            jpg_decode_scale_to_p0_config((uint32_t)video_psram_mem);   // 视频解码到P0
            scale3_to_p1_config();                        // DVP缩放输出到P1

            extern volatile uint32_t decode_num;
            extern uint32 scale3_num;

            scale3_num = 0;
            decode_num = 0;

            p0p1_switch_flag = 1;
            lcdc_set_video_en(lcd_dev, 1);
            lcd_info.lcd_p0p1_state = 3;
            os_sleep_ms(10);
            bbm_displaydecode_run = 1;
            break;

        case 2 :  // P0和P1都显示视频（分屏显示）
            os_sleep_ms(10);
            delay_open_lcd_flash(4);
            //vpp_close(vpp_dev);

            jpg_dec_scale_del();
            jpg_decode_scale_to_p0_config((uint32_t)video_psram_mem);   // 视频解码到P0
            scale3_to_p1_config();                        // DVP缩放输出到P1
            p0p1_switch_flag = 1;
            lcdc_set_video_en(lcd_dev, 1);
            lcd_info.lcd_p0p1_state = 2;  // P0/P1都显示视频
            os_sleep_ms(10);
            bbm_displaydecode_run = 1;
            break;

        case 3 :  // P0和P1都显示背景图（双画面）
            os_sleep_ms(10);
            delay_open_lcd_flash(4);
            jpg_dec_scale_del();
            // lcdc_set_video_en(lcd_dev,0);
            jpg_decode_scale_config((uint32_t)video_decode_mem);          // 视频解码到P0/P1
            scale_to_lcd_config();
            scale3_num = 0;
            decode_num = 0;
            p0p1_switch_flag = 0;
            lcdc_set_video_en(lcd_dev, 1);
            //os_sleep_ms(10);
            bbm_displaydecode_run = 1;
            break;

        default:
            printf("## un_view_switch ERR!!!!!  un_viewSwitch_flag_flag ==%d \r\n", p0p1_flag);
            break;
    }

    printf("## un_view_switch end OK****  un_viewSwitch_flag_flag ==%d \r\n", p0p1_flag);
}

/**
 * @brief 视图切换（支持P0/P1双画面切换）
 * @param p0p1_flag 切换标志（0=P0视频，1=P1视频）
 *
 * 功能说明：
 *   - 在两个显示通道（P0和P1）之间切换视频显示
 *   - 支持多种显示模式
 *   - 自动管理视频解码器和缩放器配置
 *   - 防止画面撕裂（使用延迟刷新机制）
 *
 * 显示通道说明：
 *   - P0: 主显示通道（通常连接主LCD）
 *   - P1: 辅助显示通道（可用于画中画或分屏）
 */
void view_switch(uint8_t p0p1_flag)
{
    struct lcdc_device *lcd_dev;
    struct vpp_device *vpp_dev;

    lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);
    vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);

#ifdef  P0P1_SWITCH
    // P0/P1切换模式（具体实现由编译选项控制）
    if(p0p1_flag)
    {
        bbm_displaydecode_run = 0;
        os_sleep_ms(10);
        delay_open_lcd_flash(4);

        jpg_dec_scale_del();
        //set_lcd_photo1_config(SCALE_WIDTH, SCALE_HIGH, 0);

        // set decode scale2 out  p1
        jpg_decode_scale_config((uint32_t)video_decode_mem);

        //set_lcd_photo0_config(120, 90, 0);

        // set dvp scale3 out  p0
        scale_to_lcd_config();

        //vpp_open(vpp_dev);
        p0p1_switch_flag = 0;

        lcdc_set_video_en(lcd_dev, 1);
        lcd_info.lcd_p0p1_state = 3;
        os_sleep_ms(10);
        bbm_displaydecode_run = 1;
    }
    else
    {
        bbm_displaydecode_run = 0;
        os_sleep_ms(10);
        delay_open_lcd_flash(4);


        // set decode scale2 out  p0
        jpg_dec_scale_del();
        jpg_decode_scale_to_p0_config((uint32_t)video_psram_mem);
        //set_lcd_photo1_config(120, 90, 0);
        //jpg_decode_scale_config((uint32_t)video_decode_mem);

        //scale_to_lcd_config();
        // set dvp scale3 out  p1
        scale3_to_p1_config();

        {
            extern volatile uint32_t decode_num;
            extern uint32_t scale3_num;

            scale3_num = 0;
            decode_num = 0;

#if 0
            // 清空视频缓冲区（调试用）
            hw_memset(video_decode_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
#endif
        }
        p0p1_switch_flag = 1;

        //vpp_open(vpp_dev);
        lcdc_set_video_en(lcd_dev, 1);
        lcd_info.lcd_p0p1_state = 3;
        os_sleep_ms(10);
        bbm_displaydecode_run = 1;

    }
#else
    // 旋转显示模式（具体实现由编译选项控制）
    if(p0p1_flag)
    {
        bbm_displaydecode_run = 0;
        os_sleep_ms(10);
        delay_open_lcd_flash(4);
        //lcdc_set_video_en(lcd_dev, 0);
        //lcd_info.lcd_p0p1_state = 0;

        lcdc_set_rotate_p0_up(lcd_dev, 1); // p0 up（旋转P0到上方）
        lcdc_set_rotate_p0p1_start_location(lcd_dev, (SCALE_WIDTH-120-6), 6, 0, 0);

        jpg_dec_scale_del();
        set_lcd_photo1_config(SCALE_WIDTH, SCALE_HIGH, 0);
        //set decode scale2 out  p1
        jpg_decode_scale_config((uint32_t)video_decode_mem);

        set_lcd_photo0_config(120, 90, 0);
        scale_to_lcd_config();
        #if 0
        {
            extern volatile uint32_t decode_num;
            extern uint32_t scale3_num;

            //scale3_num =0;
            //decode_num=0;
            hw_memset(video_decode_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));

            hw_memset(video_psram_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            //os_sleep_ms(10);
        }
        #endif
        //vpp_open(vpp_dev);

        lcdc_set_video_en(lcd_dev, 1);
        lcd_info.lcd_p0p1_state = 3;
        os_sleep_ms(10);
        bbm_displaydecode_run = 1;
    }
    else
    {
        bbm_displaydecode_run = 0;
        os_sleep_ms(10);

        delay_open_lcd_flash(4);
        //lcdc_set_video_en(lcd_dev, 0);
        //lcd_info.lcd_p0p1_state = 0;

        lcdc_set_rotate_p0_up(lcd_dev, 0);  // p1 up（旋转P1到上方）
        lcdc_set_rotate_p0p1_start_location(lcd_dev, 0, 0, (SCALE_WIDTH-120-6), 6);

        // set decode scale2 out  p0
        jpg_dec_scale_del();
        set_lcd_photo1_config(120, 90, 0);
        jpg_decode_scale_config((uint32_t)video_decode_mem);

        set_lcd_photo0_config(SCALE_WIDTH, SCALE_HIGH, 0);
        scale_to_lcd_config();
        #if 0
        {
            extern volatile uint32_t decode_num;
            extern uint32_t scale3_num;

            //scale3_num =0;
            //decode_num=0;
            hw_memset(video_decode_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_decode_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));

            hw_memset(video_psram_mem, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem1, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            hw_memset(video_psram_mem2, 0, (SCALE_CONFIG_W*SCALE_HIGH+SCALE_CONFIG_W*SCALE_HIGH/2));
            //os_sleep_ms(10);
        }
        #endif
        //vpp_open(vpp_dev);
        lcdc_set_video_en(lcd_dev, 1);
        lcd_info.lcd_p0p1_state = 3;

        os_sleep_ms(10);
        bbm_displaydecode_run = 1;

    }
#endif
}

// ============================================================================
// 对讲页面事件处理
// ============================================================================

/**
 * @brief 对讲页面按键事件处理函数
 * @param e LVGL事件对象
 *
 * 功能说明：
 *   处理对讲页面的所有按键事件，包括：
 *   - AD_A/KEY_MAGIC_SWITCH: 魔音切换（6种音效）
 *   - AD_LEFT/AD_RIGHT: 视图切换（画中画/分屏等）
 *   - AD_D/KEY_BACK: 退出对讲并返回主页
 *   - AD_UP/AD_DOWN: 音量调节
 *   - AD_B/KEY_IPF_SWITCH: 大头贴特效切换
 *
 * 注意事项：
 *   - 退出时会停止WiFi配对模式
 *   - 音量调节会触发动画效果
 *   - 魔音和大头贴功能由编译选项控制
 */
extern uint8_t  lcd_pair_success;  // WiFi配对成功标志

void ui_event_intercomPage(lv_event_t * e)
{
    uint32_t* key_val = (uint32_t*)e->param;           // 获取按键值
    lv_event_code_t code = lv_event_get_code(e);     // 获取事件代码
    struct vpp_device *vpp_dev;                         // VPP设备（视频处理）
    struct scale_device *scale_dev;                     // 缩放器设备
    struct dma_device *dma1_dev;                        // DMA设备
    uint32_t retval = 0;

    dma1_dev = (struct dma_device *)dev_get(HG_M2MDMA_DEVID);
    vpp_dev = (struct vpp_device *)dev_get(HG_VPP_DEVID);
    scale_dev = (struct scale_device *)dev_get(HG_SCALE1_DEVID);

    if(code == USER_KEY_EVENT)  // 用户按键事件
    {
        switch(*key_val)
        {

            case AD_A:    // 魔音功能键
#ifdef BABY_UI_MAGICSOUND  // 魔音功能编译开关
                printf("##===AD_A  \n");
            case KEY_MAGIC_SWITCH:
            {
                extern magicSound *magic_sound;  // 魔音管理器

                if(magic_sound)
                {
                    sundtype++;  // 切换到下一个音效
                    if(sundtype > 5)
                        sundtype = 0;  // 循环到第一个音效

                    printf("##===sundtype=%d \n", sundtype);
                    magicSound_set_type(magic_sound, sundtype);  // 应用新音效
                }
            }
            break;
#endif

            case AD_LEFT:
            case AD_RIGHT:    // 视图切换键

                // if(lcd_pair_success != 1)  // 未配对
                if(1)
                {
                    printf("##**************************** \r\n");
                    printf("##===un_viewSwitch_flag change \r\n");
                    printf("##**************************** \r\n");
                    un_viewSwitch_flag++;  // 切换视图模式
                        if(un_viewSwitch_flag > 3)
                            un_viewSwitch_flag = 0;

                        un_view_switch(un_viewSwitch_flag);  // 执行视图切换
                    // un_viewSwitch_flag ^= 1;

                } else {
                    printf("##===viewSwitch_flag change \n");
                    viewSwitch_flag ^= 1;  // 切换视图标志
                    view_switch(viewSwitch_flag);  // 执行视图切换

                }
            break;

            case AD_D:
            case KEY_BACK:    // 退出对讲键

                // 停止WiFi配对
                if(get_net_pair_status())
                    userPairstop();

                printf("##=========== exit pair mode  \n");

                // 停止WiFi接口（根据模式）
                if (sys_cfgs.wifi_mode == WIFI_MODE_STA) {
                    // STA模式：停止站点接口
                    ieee80211_iface_stop(WIFI_MODE_STA);

                } else {
                    // AP模式：断开所有站点连接
                    ieee80211_disassoc_all(WIFI_MODE_AP);
                    os_memset(sys_cfgs.bssid, 0, 6);  // 清空BSSID
                    syscfg_save();  // 保存配置
                }
                ipf_update_flag = 1;            // 更新IP过滤标志
                rahmen_open = 0;                 // 关闭大头贴特效
                lcd_pair_success = 0;            // 清除配对成功标志
                lv_page_select(PAGE_HOME);       // 返回主页
                break;


            case AD_DOWN:        // 音量减少键
            case KEY_VOL_DOWN:
                os_printf("## KEY_VOL_DOWN=\n");

                if(camSetParam.volumeSet > 0)  // 检查音量下限
                {
                    camSetParam.volumeSet--;
                }
                render_vol_level(camSetParam.volumeSet);  // 渲染音量级别显示
                volume_adjust(camSetParam.volumeSet);       // 调整实际音量
                volDisAnimationStart();                     // 启动音量显示动画
                os_printf("## cur_volumeSet=%d \n", camSetParam.volumeSet);
                break;

            case AD_UP:         // 音量增加键
            case KEY_VOL_UP:
                os_printf("## KEY_VOL_UP=\n");

                if(camSetParam.volumeSet < 10)  // 检查音量上限
                {
                    camSetParam.volumeSet++;
                }
                render_vol_level(camSetParam.volumeSet);  // 渲染音量级别显示
                volume_adjust(camSetParam.volumeSet);       // 调整实际音量
                volDisAnimationStart();                     // 启动音量显示动画
                os_printf("## cur_volumeSet=%d \n", camSetParam.volumeSet);
                break;

            case AD_B:             // 大头贴特效键
            case KEY_IPF_SWITCH:
                if(camera_gvar.specialeffects_index < RAHMEN_MAX_NUMS)
                {
                    //vpp_set_ifp_en(vpp_dev, 0);
                    os_sleep_ms(10);
                    get_ifp_addr(ipf_imgSrcTable[camera_gvar.specialeffects_index]);  // 获取特效图像地址
                    //vpp_set_ifp_addr(vpp_dev, (uint32_t)vpp_ifp_addr);
                    // vpp_set_ifp_en(vpp_dev, 1);
                    //ipf_index_num=camera_gvar.specialeffects_index;
                    rahmen_open = 1;  // 启用大头贴特效

                }

                // 切换到下一个特效
                if(camera_gvar.specialeffects_index < (RAHMEN_MAX_NUMS))
                    ++camera_gvar.specialeffects_index;
                else {
                        camera_gvar.specialeffects_index = 0;  // 循环到第一个特效
                        //vpp_set_ifp_en(vpp_dev, 0);
                        rahmen_open = 0;  // 关闭大头贴特效
                }
                ipf_update_flag = 1;  // 更新IP过滤标志

                break;

            default:
                break;
        }
    }
    else if(code == LV_EVENT_CLICKED)
    {
        // 点击事件处理（如有需要）
    }
}

// ============================================================================
// 对讲页面UI初始化
// ============================================================================

/**
 * @brief 对讲页面初始化函数
 *
 * 功能说明：
 *   - 创建对讲页面的所有UI元素
 *   - 配置顶部状态栏（电量、信号强度、DVR图标）
 *   - 配置底部状态栏（音量、魔音信息等）
 *   - 创建配对面板、音量面板、对话框等
 *   - 初始化WiFi配对模式
 *   - 启动视频解码显示
 *
 * UI组件：
 *   - 顶部状态栏：电量图标、WiFi信号、DVR图标
 *   - 中央区域：对讲视频显示、配对提示
 *   - 底部状态栏：音量显示、魔音模式、时间等
 *   - 浮动面板：配对面板、音量调节面板、对话框等
 *
 * 注意事项：
 *   - 页面背景色为浅蓝色（#b3d9e6）
 *   - 支持调试信息显示（DISPLAY_DEBUGINFO_ENABLE宏控制）
 *   - 根据WiFi模式自动启动配对
 */
extern uint8_t get_wifi_connect_flag(void);

void ui_intercomPage_screen_init()
{
    static lv_style_t intercomPageStyle;  // 对讲页面样式
    static lv_style_t debugstyle;          // 调试信息样式

    // 初始化调试样式
    lv_style_init(&debugstyle);
    lv_style_set_text_font(&debugstyle, &lv_font_montserrat_18);

    // 初始化页面样式
    lv_style_reset(&intercomPageStyle);
    lv_style_init(&intercomPageStyle);
    lv_style_set_width(&intercomPageStyle, lv_obj_get_width(lv_scr_act()));   // 屏幕宽度
    lv_style_set_height(&intercomPageStyle, lv_obj_get_height(lv_scr_act())); // 屏幕高度
    lv_style_set_bg_color(&intercomPageStyle, lv_color_hex(0xb3d9e6));  // 浅蓝色背景（对讲主题色）
    //lv_style_set_bg_color(&intercomPageStyle, lv_color_hex(0x000000));  // 黑色背景（备用）
    //lv_style_set_bg_opa(&intercomPageStyle, 0);  // 透明背景（备用）

    lv_style_set_shadow_color(&intercomPageStyle, lv_color_make(0x00, 0x00, 0x00));
    lv_style_set_border_width(&intercomPageStyle, 0);  // 无边框
    lv_style_set_radius(&intercomPageStyle, 0);       // 无圆角
    lv_style_set_pad_all(&intercomPageStyle, 0);       // 无内边距
    lv_style_set_pad_gap(&intercomPageStyle, 0);       // 无间隙

    // 创建页面对象
    ui_intercomPage = lv_obj_create(lv_scr_act());  // 在活动屏幕上创建

    lv_obj_clear_flag(ui_intercomPage, LV_OBJ_FLAG_SCROLLABLE);    /// 禁止滚动
    curPage_obj = ui_intercomPage;                 // 设置为当前页面对象
    lv_obj_add_style(ui_intercomPage, &intercomPageStyle, 0);
    // lv_obj_set_style_text_font(ui_intercomPage, &ui_font_alimamaShuHei16, 0);  // 阿里妈妈舒黑字体（备用）
    //lv_obj_set_style_text_font(ui_intercomPage, &simple_ch, 0);  // 简体中文字体（备用）
    //lv_obj_set_style_text_font(ui_intercomPage, &alifangyuan16, 0);  // 阿里方圆字体（备用）

    // 根据WiFi连接状态设置背景不透明度
    //if(get_wifi_connect_flag())
    //  lv_obj_set_style_bg_opa(ui_intercomPage, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 透明（备用）
    //else
        lv_obj_set_style_bg_opa(ui_intercomPage, 255, LV_PART_MAIN| LV_STATE_DEFAULT);  // 完全不透明

    // 绑定事件处理器
    lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);


#ifdef DISPLAY_DEBUGINFO_ENABLE  // 调试信息显示开关

    // 创建调试信息标签（显示网络速率等）
    ui_speedinfo_rx_obj = lv_label_create(ui_intercomPage);  // 接收速率
    ui_speedinfo_tx_obj = lv_label_create(ui_intercomPage);  // 发送速率
    ui_speedinfo_id_obj = lv_label_create(ui_intercomPage);   // 设备ID
    ui_speedinfo_num_obj = lv_label_create(ui_intercomPage); // 设备编号

    // 配置调试标签样式
    lv_obj_add_style(ui_speedinfo_rx_obj, &debugstyle, LV_STATE_DEFAULT);
    lv_obj_align(ui_speedinfo_rx_obj, LV_ALIGN_BOTTOM_LEFT, 0, 0);  // 左下角
    lv_label_set_recolor(ui_speedinfo_rx_obj, 1);  // 启用颜色重绘

    lv_obj_add_style(ui_speedinfo_tx_obj, &debugstyle, LV_STATE_DEFAULT);
    lv_obj_align(ui_speedinfo_tx_obj, LV_ALIGN_BOTTOM_LEFT, 0, -30);  // 左下角，向上偏移30px
    lv_label_set_recolor(ui_speedinfo_tx_obj, 1);

    lv_obj_add_style(ui_speedinfo_id_obj, &debugstyle, LV_STATE_DEFAULT);
    lv_obj_align(ui_speedinfo_id_obj, LV_ALIGN_BOTTOM_LEFT, 0, -60);  // 左下角，向上偏移60px
    lv_label_set_recolor(ui_speedinfo_id_obj, 1);

    lv_obj_add_style(ui_speedinfo_num_obj, &debugstyle, LV_STATE_DEFAULT);
    lv_obj_align(ui_speedinfo_num_obj, LV_ALIGN_BOTTOM_LEFT, 0, -90);  // 左下角，向上偏移90px
    lv_label_set_recolor(ui_speedinfo_num_obj, 1);
#endif

    // ========================================================================
    // 创建顶部状态栏
    // ========================================================================

    ui_intercomTopBar = lv_obj_create(ui_intercomPage);
    lv_obj_set_width(ui_intercomTopBar, lv_pct(100));   // 全宽
    lv_obj_set_height(ui_intercomTopBar, lv_pct(12));   // 12%高度
    lv_obj_set_align(ui_intercomTopBar, LV_ALIGN_TOP_MID);  // 顶部居中对齐
    lv_obj_clear_flag(ui_intercomTopBar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_intercomTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_intercomTopBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);  // 黑色背景
    lv_obj_set_style_bg_opa(ui_intercomTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 完全透明
    lv_obj_set_style_border_width(ui_intercomTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);  // 无边框
    lv_obj_set_style_pad_left(ui_intercomTopBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_intercomTopBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_intercomTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_intercomTopBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);


#if 0
    // SD卡图标（已禁用）
    ui_isdIconImg = lv_img_create(ui_intercomTopBar);
    lv_img_set_src(ui_isdIconImg, &iconSdc);
    lv_obj_set_width(ui_isdIconImg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_isdIconImg, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_isdIconImg, -32);
    lv_obj_set_y(ui_isdIconImg, 0);
    lv_obj_set_align(ui_isdIconImg, LV_ALIGN_RIGHT_MID);
    lv_obj_add_flag(ui_isdIconImg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_isdIconImg, LV_OBJ_FLAG_SCROLLABLE);

    // 根据SD卡在线状态显示/隐藏图标
    if(camera_gvar.sd_online)
        lv_obj_clear_flag(ui_isdIconImg, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(ui_isdIconImg, LV_OBJ_FLAG_HIDDEN);
#endif

#if 1
    // DVR图标
    ui_DvIconImg = lv_img_create(ui_intercomTopBar);
    lv_img_set_src(ui_DvIconImg, &iconDv_r);  // DVR录制图标
    lv_obj_set_width(ui_DvIconImg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_DvIconImg, LV_SIZE_CONTENT);
    lv_obj_align(ui_DvIconImg, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_add_flag(ui_DvIconImg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_DvIconImg, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_flag(ui_DvIconImg, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏（需要时显示）
#endif

#if 0
    // SD卡状态标签（已禁用）
    ui_iSdStaLabel = lv_label_create(ui_isdIconImg);
    lv_obj_set_width(ui_iSdStaLabel, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_iSdStaLabel, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_iSdStaLabel, LV_ALIGN_CENTER);
    lv_label_set_text(ui_iSdStaLabel, LV_SYMBOL_OK);  // 对号符号
    lv_obj_set_style_text_color(ui_iSdStaLabel, lv_color_hex(0x05F80A), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_iSdStaLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_iSdStaLabel, &lv_font_montserrat_14, LV_PART_MAIN| LV_STATE_DEFAULT);
#endif

#if 0
    // 对讲图标（已禁用）
    ui_intercomIconImg = lv_img_create(ui_intercomTopBar);
    lv_img_set_src(ui_intercomIconImg, &iconFlagPhoto);
    lv_obj_set_width(ui_intercomIconImg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_intercomIconImg, LV_SIZE_CONTENT);
    lv_obj_add_flag(ui_intercomIconImg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_intercomIconImg, LV_OBJ_FLAG_SCROLLABLE);
#endif

#if 1
    // 创建电量图标控件
    ui_intercomBatImg = lv_img_create(ui_intercomTopBar);
    lv_img_set_src(ui_intercomBatImg, get_battery_icon());  // 根据电量级别获取对应图标
    lv_obj_set_x(ui_intercomBatImg, 38);
    lv_obj_set_y(ui_intercomBatImg, 0);
    lv_obj_set_align(ui_intercomBatImg, LV_ALIGN_LEFT_MID);
    lv_obj_add_flag(ui_intercomBatImg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_intercomBatImg, LV_OBJ_FLAG_SCROLLABLE);
#else
    // 电量图标标签（备用方案）
    ui_iBatIconLabel = lv_label_create(ui_intercomTopBar);
    lv_obj_set_width(ui_iBatIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_iBatIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_iBatIconLabel, LV_ALIGN_TOP_RIGHT);
    lv_label_set_text(ui_iBatIconLabel, LV_SYMBOL_BATTERY_1);  // 电池符号
    lv_obj_set_style_text_color(ui_iBatIconLabel, lv_color_hex(0x4AA1FF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_iBatIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_iBatIconLabel, &lv_font_montserrat_22, LV_PART_MAIN| LV_STATE_DEFAULT);
#endif

    // 创建WiFi信号强度面板
    ui_signalPanel = lv_obj_create(ui_intercomTopBar);
    lv_obj_set_width(ui_signalPanel, 32);   // 信号面板宽度
    lv_obj_set_height(ui_signalPanel, 22);  // 信号面板高度
    lv_obj_set_align(ui_signalPanel, LV_ALIGN_LEFT_MID);
    lv_obj_set_flex_flow(ui_signalPanel, LV_FLEX_FLOW_ROW);  // 水平排列
    lv_obj_set_flex_align(ui_signalPanel, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(ui_signalPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_signalPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_signalPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    // lv_obj_set_style_bg_color(ui_signalPanel, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);  // 红色（调试用）
    lv_obj_set_style_bg_opa(ui_signalPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 透明背景
    lv_obj_set_style_border_width(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui_signalPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // 创建4格信号强度指示条
    for(uint8_t i = 0; i < 4; i++)
    {
        ui_signalLevels[i] = lv_obj_create(ui_signalPanel);
        lv_obj_set_width(ui_signalLevels[i], 4);      // 每格宽度4px
        lv_obj_set_height(ui_signalLevels[i], (20 - 3 * (4 - i)));  // 高度递增：8, 11, 14, 17
        lv_obj_set_align(ui_signalLevels[i], LV_ALIGN_CENTER);
        lv_obj_clear_flag(ui_signalLevels[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(ui_signalLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(ui_signalLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT);  // 灰色
        lv_obj_set_style_bg_opa(ui_signalLevels[i], 255, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(ui_signalLevels[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    }


    // ========================================================================
    // 创建底部状态栏
    // ========================================================================

    ui_intercomBtmBar = lv_obj_create(ui_intercomPage);
    lv_obj_set_width(ui_intercomBtmBar, lv_pct(100));   // 全宽
    lv_obj_set_height(ui_intercomBtmBar, lv_pct(12));   // 12%高度
    lv_obj_set_align(ui_intercomBtmBar, LV_ALIGN_BOTTOM_MID);  // 底部居中对齐
    lv_obj_clear_flag(ui_intercomBtmBar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_intercomBtmBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_intercomBtmBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);  // 黑色背景
    lv_obj_set_style_bg_opa(ui_intercomBtmBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);  // 完全透明
    lv_obj_set_style_border_width(ui_intercomBtmBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_intercomBtmBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_intercomBtmBar, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_intercomBtmBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_intercomBtmBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

#if 0
    // 时间显示标签（已禁用）
    ui_cTimeIconLabel = lv_label_create(ui_intercomBtmBar);
    lv_obj_set_width(ui_cTimeIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_cTimeIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_cTimeIconLabel, LV_ALIGN_BOTTOM_LEFT);
    //lv_label_set_text(ui_cTimeIconLabel, "2023/11/30 14:59:48");
    lv_obj_set_style_text_color(ui_cTimeIconLabel, lv_color_hex(0xF8D00B), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_cTimeIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_cTimeIconLabel, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_clock_display(ui_cTimeIconLabel, &sw_rtc, NULL);  // 显示实时时钟


    ui_RecTimeIconLabel = lv_label_create(ui_intercomBtmBar);
    lv_obj_set_width(ui_RecTimeIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_RecTimeIconLabel, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_RecTimeIconLabel, LV_ALIGN_TOP_MID);
    lv_label_set_text(ui_RecTimeIconLabel, "00:00:00");  // 录制时间
    lv_obj_set_style_text_color(ui_RecTimeIconLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_RecTimeIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_RecTimeIconLabel, &lv_font_montserrat_20, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_label_set_recolor(ui_RecTimeIconLabel, true);  // 启用颜色重绘

    lv_obj_add_flag(ui_RecTimeIconLabel, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏
#endif

#ifdef BABY_UI_MAGICSOUND
    // 魔音信息标签
    ui_voiceinfo_lable = lv_label_create(ui_intercomBtmBar);
    lv_obj_set_width(ui_voiceinfo_lable, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_voiceinfo_lable, LV_SIZE_CONTENT);
    lv_obj_align(ui_voiceinfo_lable, LV_ALIGN_RIGHT_MID, 0, 0);  // 右侧居中
    lv_label_set_text(ui_voiceinfo_lable, "Voice:normal");  // 默认显示"Voice:normal"

    lv_obj_set_style_text_color(ui_voiceinfo_lable, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_voiceinfo_lable, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_voiceinfo_lable, &lv_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_recolor(ui_voiceinfo_lable, true);  // 启用颜色重绘
#endif

    // ui_photoQualityLabel = lv_label_create(ui_intercomBtmBar);  // 照片质量标签（已禁用）
    // lv_obj_set_width( ui_photoQualityLabel, LV_SIZE_CONTENT);
    // lv_obj_set_height( ui_photoQualityLabel, LV_SIZE_CONTENT);
    // lv_obj_set_align( ui_photoQualityLabel, LV_ALIGN_BOTTOM_RIGHT);
    // lv_label_set_text(ui_photoQualityLabel,"1M");
    // lv_obj_set_style_text_color(ui_photoQualityLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    // lv_obj_set_style_text_opa(ui_photoQualityLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    // lv_obj_set_style_text_font(ui_photoQualityLabel, &lv_font_montserrat_20, LV_PART_MAIN| LV_STATE_DEFAULT);

    //lv_obj_add_event_cb(ui_intercomPage, ui_event_intercomPage, LV_EVENT_ALL, NULL);  // 绑定事件处理器（已在event_handler中统一处理）
    // ui_focusBtn = lv_imgbtn_create(ui_intercomPage);  // 对焦按钮（已禁用）
    // lv_imgbtn_set_src(ui_focusBtn, LV_IMGBTN_STATE_RELEASED, NULL, &iconFocus, NULL);
    // lv_imgbtn_set_src(ui_focusBtn, LV_IMGBTN_STATE_PRESSED, NULL, &iconFocusP, NULL);
    // lv_obj_set_width( ui_focusBtn, 168);
    // lv_obj_set_height( ui_focusBtn, 128);
    // lv_obj_set_align( ui_focusBtn, LV_ALIGN_CENTER);


    // 创建对焦图标（拍照时的对焦动画）
    ui_focusImg = lv_img_create(ui_intercomPage);
    lv_img_set_src(ui_focusImg, ui_imgset_iconFocus[0]);  // 对焦图标
    lv_obj_set_width(ui_focusImg, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_focusImg, LV_SIZE_CONTENT);
    lv_obj_add_flag(ui_focusImg, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_focusImg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(ui_focusImg, LV_ALIGN_CENTER, 0, 0);  // 居中显示

    lv_obj_add_flag(ui_focusImg, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏，拍照时显示

#if 1
    // 配对显示面板
    ui_pairPanel = lv_obj_create(ui_intercomPage);
    lv_obj_set_width(ui_pairPanel, 180);      // 宽度180px
    lv_obj_set_height(ui_pairPanel, 120);     // 高度120px
    lv_obj_set_align(ui_pairPanel, LV_ALIGN_CENTER);  // 居中显示
    lv_obj_set_flex_flow(ui_pairPanel, LV_FLEX_FLOW_COLUMN_WRAP);  // 垂直排列
    lv_obj_set_flex_align(ui_pairPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_clear_flag(ui_pairPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_pairPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);  // 白色背景
    lv_obj_set_style_bg_opa(ui_pairPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);  // 完全透明
    lv_obj_set_style_border_width(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);  // 无边框
    lv_obj_set_style_pad_left(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(ui_pairPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui_pairPanel, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏，配对时显示


    // 配对时间标签
    ui_pairTeimlabel = lv_label_create(ui_pairPanel);
    lv_obj_set_style_text_font(ui_pairTeimlabel, &alifangyuan28, 0);  // 28号大字体
    lv_label_set_recolor(ui_pairTeimlabel, 1);  // 启用颜色重绘
    lv_obj_set_style_text_color(ui_pairTeimlabel, lv_color_hex(0xFFFFFF), 0);  // 白色文字
    //lv_label_set_text(ui_pairTeimlabel, LV_SYMBOL_VOLUME_MAX);  // 音量符号（备用）
#endif


#if 0
    // 通知对话框（已禁用，使用create_confirm_dialog代替）
    ui_dialogPanel = lv_obj_create(ui_intercomPage);
    lv_obj_set_width(ui_dialogPanel, 160);
    lv_obj_set_height(ui_dialogPanel, 120);
    lv_obj_set_align(ui_dialogPanel, LV_ALIGN_CENTER);
    // lv_obj_set_flex_flow(ui_dialogPanel, LV_FLEX_FLOW_COLUMN_WRAP);
    // lv_obj_set_flex_align(ui_dialogPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(ui_dialogPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_dialogPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_dialogPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui_dialogPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_dialogPanel, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_dialogPanel, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_dialogPanel, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_dialogPanel, 5, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui_dialogPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(ui_dialogPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui_dialogPanel, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏
    lv_obj_set_style_text_font(ui_dialogPanel, &alifangyuan16, 0);


    lv_obj_t * ui_dialogTitle = lv_label_create(ui_dialogPanel);
    lv_obj_set_width(ui_dialogTitle, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_dialogTitle, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_dialogTitle, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_text_color(ui_dialogTitle, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_dialogTitle, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    //lv_obj_set_style_text_font(ui_dialogTitle, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_label_set_text(ui_dialogTitle, "提醒:");

    ui_dialogContent = lv_label_create(ui_dialogPanel);
    lv_obj_set_width(ui_dialogContent, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_dialogContent, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_dialogContent, LV_ALIGN_CENTER);
    lv_obj_set_style_text_color(ui_dialogContent, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_dialogContent, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_label_set_recolor(ui_dialogContent, 1);
    lv_label_set_text(ui_dialogContent, "退出会#ff0088 断开连接#");


    lv_obj_t *btn_cancel = lv_btn_create(ui_dialogPanel);
    lv_obj_set_size(btn_cancel, 36, 26);
    lv_obj_set_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT);

    lv_obj_t *label_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(label_cancel, "取消");
    lv_obj_set_align(label_cancel, LV_ALIGN_CENTER);

    lv_obj_t *btn_confirm = lv_btn_create(ui_dialogPanel);
    lv_obj_set_size(btn_confirm, 36, 26);
    lv_obj_set_align(btn_confirm, LV_ALIGN_BOTTOM_RIGHT);

    lv_obj_t *label_confirm = lv_label_create(btn_confirm);
    lv_label_set_text(label_confirm, "继续");
    lv_obj_set_align(label_confirm, LV_ALIGN_CENTER);

#endif



    // 创建麦克风图片对象（用于显示录音状态）
    mic_img = lv_img_create(ui_intercomPage);
    lv_img_set_src(mic_img, &mkf30);
    lv_obj_set_pos(mic_img, 105, 5);
    lv_obj_set_size(mic_img, 30, 30);
    lv_obj_add_flag(mic_img, LV_OBJ_FLAG_HIDDEN);  // 默认隐藏



#if 1   // 音量显示UI
    // 音量调节面板
    ui_volPanel = lv_obj_create(ui_intercomPage);
    lv_obj_set_width(ui_volPanel, 160);   // 宽度160px
    lv_obj_set_height(ui_volPanel, 120);  // 高度120px
    lv_obj_set_align(ui_volPanel, LV_ALIGN_CENTER);  // 居中显示
    lv_obj_set_flex_flow(ui_volPanel, LV_FLEX_FLOW_COLUMN_WRAP);  // 垂直排列
    lv_obj_set_flex_align(ui_volPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_clear_flag(ui_volPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_volPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);  // 白色背景
    lv_obj_set_style_bg_opa(ui_volPanel, 255, LV_PART_MAIN | LV_STATE_DEFAULT);  // 完全不透明
    lv_obj_set_style_border_width(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(ui_volPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui_volPanel, LV_OBJ_FLAG_HIDDEN);   // 默认隐藏，调节音量时显示

    #if 1
    // 音量图标标签
    ui_lisglabel = lv_label_create(ui_volPanel);
    lv_obj_set_style_text_font(ui_lisglabel, &lv_font_montserrat_28, 0);  // 28号大字体
    lv_obj_set_style_text_color(ui_lisglabel, lv_color_hex(0xFCA702), 0);  // 橙色
    lv_label_set_text(ui_lisglabel, LV_SYMBOL_VOLUME_MAX);  // 音量符号

    #else
    // 音量图标图片（备用方案）
    lv_obj_t *ui_lisgImage = lv_img_create(ui_volPanel);
    lv_img_set_src(ui_lisgImage, &iconMenuVolume1);
    lv_obj_set_width(ui_lisgImage, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_lisgImage, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_lisgImage, LV_ALIGN_CENTER);
    lv_obj_add_flag(ui_lisgImage, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_clear_flag(ui_lisgImage, LV_OBJ_FLAG_SCROLLABLE);
    #endif

    // 音量等级条容器（10格显示）
    lv_obj_t * ui_list = lv_obj_create(ui_volPanel);
    lv_obj_set_width(ui_list, 180);
    lv_obj_set_height(ui_list, 40);
    lv_obj_set_align(ui_list, LV_ALIGN_CENTER);
    lv_obj_set_flex_flow(ui_list, LV_FLEX_FLOW_ROW);  // 水平排列
    lv_obj_set_flex_align(ui_list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(ui_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_list, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_list, 0, LV_PART_MAIN | LV_STATE_DEFAULT);  // 透明背景
    lv_obj_set_style_border_width(ui_list, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    // 创建10格音量等级条
    for(uint8_t i = 0; i < 10; i++)
    {
        ui_volumeLevels[i] = lv_obj_create(ui_list);
        lv_obj_set_width(ui_volumeLevels[i], 6);   // 宽度6px
        lv_obj_set_height(ui_volumeLevels[i], 16);  // 高度16px
        lv_obj_set_align(ui_volumeLevels[i], LV_ALIGN_CENTER);
        lv_obj_clear_flag(ui_volumeLevels[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(ui_volumeLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(ui_volumeLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT);  // 默认灰色
        lv_obj_set_style_bg_opa(ui_volumeLevels[i], 255, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(ui_volumeLevels[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    }


    // 边界保护：确保音量在有效范围内
    if(camSetParam.volumeSet > 10)
        camSetParam.volumeSet = 10;

    // 渲染当前音量级别
    render_vol_level(camSetParam.volumeSet);
#endif

    // 设置页面背景为黑色（对讲视频显示）
    lv_obj_set_style_bg_color(ui_intercomPage, lv_color_hex(0x000000), 0);

    #if 1
    // 启动WiFi配对功能
    if (sys_cfgs.wifi_mode == WIFI_MODE_STA) {
        ieee80211_iface_start(WIFI_MODE_STA);  // 启动STA模式
        os_sleep_ms(50);
    }
    userPairStart();  // 启动用户配对流程
    #endif

}  // ui_intercomPage_screen_init 函数结束

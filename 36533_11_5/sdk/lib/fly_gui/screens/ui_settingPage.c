#include "sys_config.h"
#include "typesdef.h"
#include "keyScan.h"
#include "lib/lcd/lcd.h"
#include "../lvgl.h"
#include "ui_language.h"
#include "fly_demo.h"
#include "chip/txw81x/sysctrl.h"
#include "lv_obj.h"
#include "lv_obj_tree.h"
#include "lv_style.h"
#include "lv_style_gen.h"
#include "lv_obj_pos.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// 声明全局对象
lv_obj_t *ui_settTopBar;

// 存储列表项对象的引用（导出给 fly_demo.c 中的刷新函数使用）
lv_obj_t *setting_items[5];

// 版本对话框全局变量
static lv_obj_t *g_version_dialog = NULL;
static uint8_t g_version_dialog_showing = 0;

// 恢复出厂设置确认对话框标志（对话框通过回调函数自己管理生命周期）
static uint8_t g_factory_reset_dialog_showing = 0;
// 恢复出厂对话框对象和选项按钮
static lv_obj_t *g_factory_reset_dialog = NULL;
static lv_obj_t *g_factory_reset_options[2] = {NULL, NULL};  // 0=取消, 1=确认
static uint8_t g_factory_reset_option_index = 1;  // 默认选中"确认"（更安全）

// 语言选择对话框全局变量
static lv_obj_t *g_language_dialog = NULL;
static lv_obj_t *g_language_options[2] = {NULL, NULL};  // 两个语言选项按钮
static uint8_t g_language_dialog_showing = 0;
static uint8_t g_language_option_index = 0;  // 0=English, 1=Chinese

// ============================================================================
// 函数前置声明
// ============================================================================
static void remove_menu_items_from_group(void);
static void add_menu_items_to_group(void);

// 音量调节对话框全局变量
static lv_obj_t *g_volume_dialog = NULL;
static lv_obj_t *g_volume_icon_label = NULL;  // 音量图标标签
static lv_obj_t *g_volume_levels[10];    // 10格音量等级条
static uint8_t g_volume_dialog_showing = 0;

// 自动关机对话框全局变量
static lv_obj_t *g_autooff_dialog = NULL;
static lv_obj_t *g_autooff_options[4];  // 4个自动关机选项按钮
static uint8_t g_autooff_dialog_showing = 0;
static uint8_t g_autooff_option_index = 0;  // 默认选中"关闭"

// 声明"设置"标题图片资源
extern const lv_img_dsc_t settingword;

// 声明图标资源
extern const lv_img_dsc_t iconMenuLanguage;
extern const lv_img_dsc_t iconMenuSoff;
extern const lv_img_dsc_t iconMenuSoff1;
extern const lv_img_dsc_t iconMenuVolume;
extern const lv_img_dsc_t iconMenuVolume1;
extern const lv_img_dsc_t iconMenuFormat;  // 恢复出厂设置图标
extern const lv_img_dsc_t iconMenuFormat1;
extern const lv_img_dsc_t iconMenuVersion;
extern const lv_img_dsc_t iconMenuVersion1;

// 创建并显示版本信息对话框
static void show_version_dialog(void)
{
    os_printf("【SettingVersion】显示版本对话框\r\n");

    // 检查对话框对象是否有效，如果无效则删除并重新创建
    if(g_version_dialog != NULL)
    {
        // 尝试检查对象是否已被删除（通过检查父对象）
        lv_obj_t *parent = lv_obj_get_parent(g_version_dialog);
        if(parent == NULL)
        {
            os_printf("【SettingVersion】检测到对话框对象已失效，重新创建\r\n");
            g_version_dialog = NULL;
        }
    }

    // 创建对话框容器（如果尚未创建或需要重新创建）
    if(g_version_dialog == NULL)
    {
        g_version_dialog = lv_obj_create(lv_scr_act());
        lv_obj_set_size(g_version_dialog, 150, 80);
        lv_obj_center(g_version_dialog);

        // 对话框样式
        lv_obj_set_style_bg_color(g_version_dialog, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(g_version_dialog, 240, 0);
        lv_obj_set_style_border_width(g_version_dialog, 2, 0);
        lv_obj_set_style_border_color(g_version_dialog, lv_color_hex(0xFFD700), 0);  // 金黄色边框
        lv_obj_set_style_radius(g_version_dialog, 10, 0);
        lv_obj_set_style_pad_all(g_version_dialog, 8, 0);

        // 添加标题文本
        lv_obj_t *title_label = lv_label_create(g_version_dialog);
        lv_label_set_text(title_label, "Version");
        lv_obj_set_style_text_color(title_label, lv_color_hex(0x808080), 0);
        lv_obj_set_style_text_font(title_label, &alifangyuan16, 0);
        lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 8);

        // 添加版本号文本
        lv_obj_t *version_label = lv_label_create(g_version_dialog);
        lv_label_set_text(version_label, "V1.0");
        lv_obj_set_style_text_color(version_label, lv_color_hex(0x1E90FF), 0);
        lv_obj_set_style_text_font(version_label, &alifangyuan16, 0);  // 使用大字体
        lv_obj_align(version_label, LV_ALIGN_CENTER, 0, 5);
    }
    else
    {
        // 对话框已存在，只需显示
        lv_obj_clear_flag(g_version_dialog, LV_OBJ_FLAG_HIDDEN);
    }

    // 设置对话框显示标志
    g_version_dialog_showing = 1;

    // 从输入组中移除菜单项，防止拨杆影响列表
    remove_menu_items_from_group();

    os_printf("【SettingVersion】对话框显示完成\r\n");
}

// 刷新语言选项的高亮状态
static void refresh_language_option_highlight(void)
{
    for(int i = 0; i < 2; i++)
    {
        if(g_language_options[i] != NULL)
        {
            if(i == g_language_option_index)
            {
                // 选中项：黄色背景 + 金色边框
                lv_obj_add_state(g_language_options[i], LV_STATE_FOCUSED);
            }
            else
            {
                // 未选中项：移除选中状态
                lv_obj_clear_state(g_language_options[i], LV_STATE_FOCUSED);
            }
        }
    }
}

// 创建并显示语言选择对话框
static void show_language_dialog(void)
{
    os_printf("【SettingLanguage】显示语言选择对话框\r\n");

    // 检查对话框对象是否有效，如果无效则删除并重新创建
    if(g_language_dialog != NULL)
    {
        lv_obj_t *parent = lv_obj_get_parent(g_language_dialog);
        if(parent == NULL)
        {
            os_printf("【SettingLanguage】检测到对话框对象已失效，重新创建\r\n");
            g_language_dialog = NULL;
            // 清空选项数组，避免使用已失效的对象指针
            memset(g_language_options, 0, sizeof(g_language_options));
        }
    }

    // 创建对话框容器（如果尚未创建或需要重新创建）
    if(g_language_dialog == NULL)
    {
        g_language_dialog = lv_obj_create(lv_scr_act());
        lv_obj_set_size(g_language_dialog, 180, 140);
        lv_obj_center(g_language_dialog);

        // 对话框样式
        lv_obj_set_style_bg_color(g_language_dialog, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(g_language_dialog, 240, 0);
        lv_obj_set_style_border_width(g_language_dialog, 2, 0);
        lv_obj_set_style_border_color(g_language_dialog, lv_color_hex(0xFFD700), 0);  // 金黄色边框
        lv_obj_set_style_radius(g_language_dialog, 10, 0);
        lv_obj_set_style_pad_all(g_language_dialog, 8, 0);

        // 添加标题文本
        lv_obj_t *title_label = lv_label_create(g_language_dialog);
        lv_label_set_text(title_label, (const char *)ui_language_switch[camSetParam.languageType][LANGUAGE_STR]);
        lv_obj_set_style_text_color(title_label, lv_color_hex(0x808080), 0);
        lv_obj_set_style_text_font(title_label, &alifangyuan16, 0);
        lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 5);

        // 创建两个语言选项按钮
        for(int i = 0; i < 2; i++)
        {
            g_language_options[i] = lv_obj_create(g_language_dialog);
            lv_obj_set_size(g_language_options[i], 160, 40);
            lv_obj_set_pos(g_language_options[i], 10, 35 + i * 45);

            // 按钮样式
            lv_obj_set_style_bg_color(g_language_options[i], lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_bg_opa(g_language_options[i], LV_OPA_COVER, 0);
            lv_obj_set_style_radius(g_language_options[i], 8, 0);
            lv_obj_set_style_border_width(g_language_options[i], 2, 0);
            lv_obj_set_style_border_color(g_language_options[i], lv_color_hex(0xFFD700), 0);

            // 聚焦样式：黄色背景
            lv_obj_set_style_bg_color(g_language_options[i], lv_color_hex(0xFFE066), LV_STATE_FOCUSED);
            lv_obj_set_style_bg_opa(g_language_options[i], LV_OPA_COVER, LV_STATE_FOCUSED);

            // 按下样式：更深的金黄色
            lv_obj_set_style_bg_color(g_language_options[i], lv_color_hex(0xFFD700), LV_STATE_PRESSED);

            // 选项文本
            lv_obj_t *option_label = lv_label_create(g_language_options[i]);
            if(i == 0)  // English
            {
                lv_label_set_text(option_label, (const char *)ui_language_switch[camSetParam.languageType][LANGUAGE_EN_STR]);
            }
            else  // Chinese
            {
                lv_label_set_text(option_label, (const char *)ui_language_switch[camSetParam.languageType][LANGUAGE_CN_STR]);
            }
            lv_obj_center(option_label);

            // 设置样式
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x333333), LV_STATE_DEFAULT);
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x000000), LV_STATE_FOCUSED);
            lv_obj_set_style_text_font(option_label, &alifangyuan16, 0);
        }

        // 初始化选中索引（基于当前语言）
        g_language_option_index = camSetParam.languageType;
        refresh_language_option_highlight();
    }
    else
    {
        // 对话框已存在，只需显示
        lv_obj_clear_flag(g_language_dialog, LV_OBJ_FLAG_HIDDEN);

        // 更新选中索引和显示文本
        g_language_option_index = camSetParam.languageType;
        refresh_language_option_highlight();
    }

    // 设置对话框显示标志
    g_language_dialog_showing = 1;

    // 从输入组中移除菜单项，防止拨杆影响列表
    remove_menu_items_from_group();

    os_printf("【SettingLanguage】对话框显示完成，当前选项: %d\r\n", g_language_option_index);
}

// 应用语言更改
static void apply_language_change(uint8_t new_language)
{
    os_printf("【SettingLanguage】应用语言更改: %d -> %d\r\n", camSetParam.languageType, new_language);

    // 更新语言设置
    camSetParam.languageType = new_language;

    // 保存到SPI Flash
    fly_info_dlysave(10);  // 延迟10秒保存

    // 刷新设置页面的所有标签
    const int setting_text_indices[] = {
        LANGUAGE_STR,       // 语言
        XN_AUTOOFF_STR,     // 光度
        XN_VOLUME_STR,      // 音量
        XN_DEFAULTSET_STR,  // 恢复出厂
        XN_VERSION_STR      // 固件版本
    };

    for(int i = 0; i < 5; i++)
    {
        if(setting_items[i] != NULL)
        {
            // 获取标签对象（菜单项的第二个子对象）
            lv_obj_t *item = setting_items[i];
            lv_obj_t *label = lv_obj_get_child(item, 1);  // 第一个子对象是图标，第二个是标签
            if(label != NULL)
            {
                lv_label_set_text(label, (const char *)ui_language_switch[camSetParam.languageType][setting_text_indices[i]]);
            }
        }
    }

    // TODO: 刷新其他页面的UI文本（主页、相机页、对讲页、相册页）

    os_printf("【SettingLanguage】语言更改已应用\r\n");
}

// 刷新音量等级显示（照搬相册页面设计）
static void refresh_volume_level_display(void)
{
    // 更新音量图标
    if(g_volume_icon_label != NULL)
    {
        if(camSetParam.volumeSet == 0)
        {
            lv_label_set_text(g_volume_icon_label, LV_SYMBOL_MUTE);  // 静音
            lv_obj_set_style_text_color(g_volume_icon_label, lv_color_hex(0x6D6C6C), 0);  // 灰色
        }
        else if(camSetParam.volumeSet > 6)
        {
            lv_label_set_text(g_volume_icon_label, LV_SYMBOL_VOLUME_MAX);  // 大音量
            lv_obj_set_style_text_color(g_volume_icon_label, lv_color_hex(0xFCA702), 0);  // 橙色
        }
        else
        {
            lv_label_set_text(g_volume_icon_label, LV_SYMBOL_VOLUME_MID);  // 中音量
            lv_obj_set_style_text_color(g_volume_icon_label, lv_color_hex(0xFCA702), 0);  // 橙色
        }
    }

    // 更新10格音量条显示
    for(int i = 0; i < 10; i++)
    {
        if(g_volume_levels[i] != NULL)
        {
            if(i < camSetParam.volumeSet)
                lv_obj_set_style_bg_color(g_volume_levels[i], lv_color_hex(0xFCA702), LV_PART_MAIN | LV_STATE_DEFAULT);  // 橙色
            else
                lv_obj_set_style_bg_color(g_volume_levels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT);  // 灰色
        }
    }
}

// 创建并显示音量调节对话框（照搬相册页面设计）
static void show_volume_dialog(void)
{
    os_printf("【SettingVolume】显示音量调节对话框，当前音量: %d\r\n", camSetParam.volumeSet);

    // 检查对话框对象是否有效，如果无效则删除并重新创建
    if(g_volume_dialog != NULL)
    {
        lv_obj_t *parent = lv_obj_get_parent(g_volume_dialog);
        if(parent == NULL)
        {
            os_printf("【SettingVolume】检测到对话框对象已失效，重新创建\r\n");
            g_volume_dialog = NULL;
            g_volume_icon_label = NULL;  // 清空图标标签指针
            // 清空音量等级数组，避免使用已失效的对象指针
            memset(g_volume_levels, 0, sizeof(g_volume_levels));
        }
    }

    // 创建对话框容器（如果尚未创建或需要重新创建）
    if(g_volume_dialog == NULL)
    {
        g_volume_dialog = lv_obj_create(lv_scr_act());
        lv_obj_set_size(g_volume_dialog, 160, 120);  // 相册页面的尺寸
        lv_obj_center(g_volume_dialog);

        // 对话框样式（照搬相册页面）
        lv_obj_set_flex_flow(g_volume_dialog, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(g_volume_dialog, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(g_volume_dialog, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(g_volume_dialog, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(g_volume_dialog, 255, 0);  // 完全不透明
        lv_obj_set_style_border_width(g_volume_dialog, 0, 0);  // 无边框
        lv_obj_set_style_pad_all(g_volume_dialog, 0, 0);
        lv_obj_set_style_pad_row(g_volume_dialog, 0, 0);
        lv_obj_set_style_pad_column(g_volume_dialog, 0, 0);

        // 创建音量图标（照搬相册页面）
        g_volume_icon_label = lv_label_create(g_volume_dialog);
        lv_obj_set_style_text_font(g_volume_icon_label, &lv_font_montserrat_28, 0);  // 使用系统字体
        lv_obj_set_style_text_color(g_volume_icon_label, lv_color_hex(0xFCA702), 0);

        // 创建音量等级显示容器（照搬相册页面）
        lv_obj_t *volume_list = lv_obj_create(g_volume_dialog);
        lv_obj_set_size(volume_list, 180, 40);
        lv_obj_set_flex_flow(volume_list, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(volume_list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(volume_list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(volume_list, 0, 0);
        lv_obj_set_style_bg_color(volume_list, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(volume_list, 0, 0);  // 透明背景
        lv_obj_set_style_border_width(volume_list, 0, 0);
        lv_obj_set_style_pad_all(volume_list, 0, 0);

        // 创建10个音量等级条（照搬相册页面：6x16）
        for(int i = 0; i < 10; i++)
        {
            g_volume_levels[i] = lv_obj_create(volume_list);
            lv_obj_set_size(g_volume_levels[i], 6, 16);  // 相册页面的尺寸
            lv_obj_clear_flag(g_volume_levels[i], LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_style_radius(g_volume_levels[i], 0, 0);
            lv_obj_set_style_bg_color(g_volume_levels[i], lv_color_hex(0x6D6C6C), 0);  // 默认灰色
            lv_obj_set_style_bg_opa(g_volume_levels[i], 255, 0);
            lv_obj_set_style_border_width(g_volume_levels[i], 0, 0);
        }

        // 初始化音量显示
        refresh_volume_level_display();
    }
    else
    {
        // 对话框已存在，只需显示
        lv_obj_clear_flag(g_volume_dialog, LV_OBJ_FLAG_HIDDEN);

        // 更新音量显示
        refresh_volume_level_display();
    }

    // 设置对话框显示标志
    g_volume_dialog_showing = 1;

    // 从输入组中移除菜单项，防止拨杆影响列表
    remove_menu_items_from_group();

    os_printf("【SettingVolume】对话框显示完成\r\n");
}

// 应用音量更改
static void apply_volume_change(void)
{
    os_printf("【SettingVolume】应用音量更改: %d\r\n", camSetParam.volumeSet);

    // 调整实际音量输出
    volume_adjust(camSetParam.volumeSet);

    // 保存到SPI Flash
    fly_info_dlysave(10);  // 延迟10秒保存

    os_printf("【SettingVolume】音量更改已应用\r\n");
}

// ============================================================================
// 自动关机设置相关函数
// ============================================================================

// 刷新自动关机选项的高亮状态
static void refresh_autooff_option_highlight(void)
{
    for(int i = 0; i < 4; i++)
    {
        if(g_autooff_options[i] != NULL)
        {
            if(i == g_autooff_option_index)
            {
                // 选中项：黄色背景
                lv_obj_add_state(g_autooff_options[i], LV_STATE_FOCUSED);
            }
            else
            {
                // 未选中项：移除选中状态
                lv_obj_clear_state(g_autooff_options[i], LV_STATE_FOCUSED);
            }
        }
    }
}

// 创建并显示自动关机设置对话框
static void show_autooff_dialog(void)
{
    os_printf("【SettingAutoOff】显示自动关机设置对话框\r\n");

    // 检查对话框对象是否有效
    if(g_autooff_dialog != NULL)
    {
        lv_obj_t *parent = lv_obj_get_parent(g_autooff_dialog);
        if(parent == NULL)
        {
            os_printf("【SettingAutoOff】检测到对话框对象已失效，重新创建\r\n");
            g_autooff_dialog = NULL;
            memset(g_autooff_options, 0, sizeof(g_autooff_options));
        }
    }

    // 创建对话框容器
    if(g_autooff_dialog == NULL)
    {
        g_autooff_dialog = lv_obj_create(lv_scr_act());
        lv_obj_set_size(g_autooff_dialog, 200, 180);
        lv_obj_center(g_autooff_dialog);

        // 对话框样式
        lv_obj_set_style_bg_color(g_autooff_dialog, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(g_autooff_dialog, 240, 0);
        lv_obj_set_style_border_width(g_autooff_dialog, 2, 0);
        lv_obj_set_style_border_color(g_autooff_dialog, lv_color_hex(0xFFD700), 0);
        lv_obj_set_style_radius(g_autooff_dialog, 10, 0);
        lv_obj_set_style_pad_all(g_autooff_dialog, 8, 0);

        // 添加标题文本
        lv_obj_t *title_label = lv_label_create(g_autooff_dialog);
        lv_label_set_text(title_label, (const char *)ui_language_switch[camSetParam.languageType][XN_AUTOOFF_STR]);
        lv_obj_set_style_text_color(title_label, lv_color_hex(0x808080), 0);
        lv_obj_set_style_text_font(title_label, &alifangyuan16, 0);
        lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 5);

        // 自动关机选项文本
        const char *autooff_texts[4];
        if(camSetParam.languageType == 0) {  // English
            autooff_texts[0] = "Off";
            autooff_texts[1] = "1 Min";
            autooff_texts[2] = "3 Min";
            autooff_texts[3] = "5 Min";
        } else {  // Chinese
            autooff_texts[0] = "关闭";
            autooff_texts[1] = "1分钟";
            autooff_texts[2] = "3分钟";
            autooff_texts[3] = "5分钟";
        }

        // 创建4个选项按钮
        for(int i = 0; i < 4; i++)
        {
            g_autooff_options[i] = lv_obj_create(g_autooff_dialog);
            lv_obj_set_size(g_autooff_options[i], 180, 32);
            lv_obj_set_pos(g_autooff_options[i], 10, 30 + i * 37);

            // 按钮样式
            lv_obj_set_style_bg_color(g_autooff_options[i], lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_bg_opa(g_autooff_options[i], LV_OPA_COVER, 0);
            lv_obj_set_style_radius(g_autooff_options[i], 8, 0);
            lv_obj_set_style_border_width(g_autooff_options[i], 2, 0);
            lv_obj_set_style_border_color(g_autooff_options[i], lv_color_hex(0xFFD700), 0);

            // 聚焦样式
            lv_obj_set_style_bg_color(g_autooff_options[i], lv_color_hex(0xFFE066), LV_STATE_FOCUSED);
            lv_obj_set_style_bg_opa(g_autooff_options[i], LV_OPA_COVER, LV_STATE_FOCUSED);

            // 按下样式
            lv_obj_set_style_bg_color(g_autooff_options[i], lv_color_hex(0xFFD700), LV_STATE_PRESSED);

            // 选项文本
            lv_obj_t *option_label = lv_label_create(g_autooff_options[i]);
            lv_label_set_text(option_label, autooff_texts[i]);
            lv_obj_center(option_label);

            // 设置样式
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x333333), LV_STATE_DEFAULT);
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x000000), LV_STATE_FOCUSED);
            lv_obj_set_style_text_font(option_label, &alifangyuan16, 0);
        }

        // 初始化选中索引
        g_autooff_option_index = camSetParam.autOffSet;
        refresh_autooff_option_highlight();
    }
    else
    {
        // 对话框已存在，只需显示
        lv_obj_clear_flag(g_autooff_dialog, LV_OBJ_FLAG_HIDDEN);

        // 更新选中索引
        g_autooff_option_index = camSetParam.autOffSet;
        refresh_autooff_option_highlight();
    }

    // 设置对话框显示标志
    g_autooff_dialog_showing = 1;

    // 从输入组中移除菜单项，防止拨杆影响列表
    remove_menu_items_from_group();

    os_printf("【SettingAutoOff】对话框显示完成，当前选项: %d\r\n", g_autooff_option_index);
}

// 应用自动关机设置更改
static void apply_autooff_change(void)
{
    os_printf("【SettingAutoOff】应用自动关机设置: %d\r\n", g_autooff_option_index);

    // 更新自动关机设置
    camSetParam.autOffSet = g_autooff_option_index;

    // 保存到SPI Flash
    fly_info_dlysave(10);  // 延迟10秒保存

    os_printf("【SettingAutoOff】自动关机设置已应用\r\n");
}

// ============================================================================
// 输入组管理函数
// ============================================================================

// 从输入组中移除所有菜单项（对话框显示时调用）
static void remove_menu_items_from_group(void)
{
    if(setting_group != NULL)
    {
        for(int i = 0; i < 5; i++)
        {
            if(setting_items[i] != NULL)
            {
                lv_group_remove_obj(setting_items[i]);
            }
        }
        os_printf("【SettingGroup】菜单项已从输入组移除\r\n");
    }
}

// 将所有菜单项重新添加到输入组（对话框关闭时调用）
static void add_menu_items_to_group(void)
{
    if(setting_group != NULL)
    {
        for(int i = 0; i < 5; i++)
        {
            if(setting_items[i] != NULL)
            {
                lv_group_add_obj(setting_group, setting_items[i]);
            }
        }
        // 恢复当前选中项的焦点
        if(setting_items[camera_gvar.setting_list_index] != NULL)
        {
            lv_group_focus_obj(setting_items[camera_gvar.setting_list_index]);
        }
        os_printf("【SettingGroup】菜单项已重新添加到输入组，当前索引: %d\r\n", camera_gvar.setting_list_index);
    }
}

// ============================================================================
// 恢复出厂设置相关函数
// ============================================================================

// 刷新恢复出厂对话框选项的高亮状态
static void refresh_factory_reset_option_highlight(void)
{
    for(int i = 0; i < 2; i++)
    {
        if(g_factory_reset_options[i] != NULL)
        {
            if(i == g_factory_reset_option_index)
            {
                // 选中项：黄色背景
                lv_obj_add_state(g_factory_reset_options[i], LV_STATE_FOCUSED);
            }
            else
            {
                // 未选中项：移除选中状态
                lv_obj_clear_state(g_factory_reset_options[i], LV_STATE_FOCUSED);
            }
        }
    }
}

// 创建并显示恢复出厂设置确认对话框（参考语言对话框实现）
static void show_factory_reset_dialog(void)
{
    os_printf("【恢复出厂】显示确认对话框\r\n");

    // 检查对话框对象是否有效，如果无效则删除并重新创建
    if(g_factory_reset_dialog != NULL)
    {
        lv_obj_t *parent = lv_obj_get_parent(g_factory_reset_dialog);
        if(parent == NULL)
        {
            os_printf("【恢复出厂】检测到对话框对象已失效，重新创建\r\n");
            g_factory_reset_dialog = NULL;
            memset(g_factory_reset_options, 0, sizeof(g_factory_reset_options));
        }
    }

    // 创建对话框容器（如果尚未创建或需要重新创建）
    if(g_factory_reset_dialog == NULL)
    {
        g_factory_reset_dialog = lv_obj_create(lv_scr_act());
        lv_obj_set_size(g_factory_reset_dialog, 220, 140);
        lv_obj_center(g_factory_reset_dialog);

        // 对话框样式（与语言对话框一致）
        lv_obj_set_style_bg_color(g_factory_reset_dialog, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(g_factory_reset_dialog, 240, 0);
        lv_obj_set_style_border_width(g_factory_reset_dialog, 2, 0);
        lv_obj_set_style_border_color(g_factory_reset_dialog, lv_color_hex(0xFFD700), 0);  // 金黄色边框
        lv_obj_set_style_radius(g_factory_reset_dialog, 10, 0);
        lv_obj_set_style_pad_all(g_factory_reset_dialog, 8, 0);

        // 添加提示文本
        lv_obj_t *msg_label = lv_label_create(g_factory_reset_dialog);
        if(camSetParam.languageType == 0) {
            lv_label_set_text(msg_label, "Reset to default?");
        } else {
            lv_label_set_text(msg_label, "恢复出厂设置吗");
        }
        lv_obj_set_style_text_color(msg_label, lv_color_hex(0x333333), 0);
        lv_obj_set_style_text_font(msg_label, &alifangyuan16, 0);
        lv_obj_align(msg_label, LV_ALIGN_TOP_MID, 0, 8);

        // 创建两个选项按钮（取消、确认）
        const char *btn_texts[2] = {NULL, NULL};
        if(camSetParam.languageType == 0) {
            btn_texts[0] = "Cancel";
            btn_texts[1] = "Confirm";
        } else {
            btn_texts[0] = "取消";
            btn_texts[1] = "确定";
        }

        for(int i = 0; i < 2; i++)
        {
            g_factory_reset_options[i] = lv_obj_create(g_factory_reset_dialog);
            lv_obj_set_size(g_factory_reset_options[i], 90, 40);
            lv_obj_set_pos(g_factory_reset_options[i], 15 + i * 100, 45);

            // 按钮样式
            lv_obj_set_style_bg_color(g_factory_reset_options[i], lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_bg_opa(g_factory_reset_options[i], LV_OPA_COVER, 0);
            lv_obj_set_style_radius(g_factory_reset_options[i], 8, 0);
            lv_obj_set_style_border_width(g_factory_reset_options[i], 2, 0);
            lv_obj_set_style_border_color(g_factory_reset_options[i], lv_color_hex(0xFFD700), 0);

            // 聚焦样式：黄色背景
            lv_obj_set_style_bg_color(g_factory_reset_options[i], lv_color_hex(0xFFE066), LV_STATE_FOCUSED);
            lv_obj_set_style_bg_opa(g_factory_reset_options[i], LV_OPA_COVER, LV_STATE_FOCUSED);

            // 按下样式：更深的金黄色
            lv_obj_set_style_bg_color(g_factory_reset_options[i], lv_color_hex(0xFFD700), LV_STATE_PRESSED);

            // 按钮文本
            lv_obj_t *option_label = lv_label_create(g_factory_reset_options[i]);
            lv_label_set_text(option_label, btn_texts[i]);
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x333333), LV_STATE_DEFAULT);
            lv_obj_set_style_text_color(option_label, lv_color_hex(0x000000), LV_STATE_FOCUSED);
            lv_obj_set_style_text_font(option_label, &alifangyuan16, 0);
            lv_obj_center(option_label);
        }

        // 初始化选中索引（默认选中"确认"，更安全）
        g_factory_reset_option_index = 1;
        refresh_factory_reset_option_highlight();
    }
    else
    {
        // 对话框已存在，只需显示
        lv_obj_clear_flag(g_factory_reset_dialog, LV_OBJ_FLAG_HIDDEN);

        // 更新选中索引
        g_factory_reset_option_index = 1;  // 默认选中"确认"
        refresh_factory_reset_option_highlight();
    }

    // 设置对话框显示标志
    g_factory_reset_dialog_showing = 1;

    // 从输入组中移除菜单项，防止拨杆影响列表
    remove_menu_items_from_group();

    os_printf("【恢复出厂】对话框显示完成，当前选项: %d\r\n", g_factory_reset_option_index);
}

// 清理所有对话框对象和状态（在退出设置页面时调用）
static void cleanup_all_dialogs(void)
{
    os_printf("【SettingPage】清理所有对话框对象\r\n");

    // 删除版本对话框
    if(g_version_dialog != NULL)
    {
        lv_obj_del(g_version_dialog);
        g_version_dialog = NULL;
    }
    g_version_dialog_showing = 0;

    // 删除语言对话框
    if(g_language_dialog != NULL)
    {
        lv_obj_del(g_language_dialog);
        g_language_dialog = NULL;
    }
    g_language_dialog_showing = 0;
    memset(g_language_options, 0, sizeof(g_language_options));

    // 删除音量对话框
    if(g_volume_dialog != NULL)
    {
        lv_obj_del(g_volume_dialog);
        g_volume_dialog = NULL;
    }
    g_volume_dialog_showing = 0;
    g_volume_icon_label = NULL;
    memset(g_volume_levels, 0, sizeof(g_volume_levels));

    // 删除自动关机对话框
    if(g_autooff_dialog != NULL)
    {
        lv_obj_del(g_autooff_dialog);
        g_autooff_dialog = NULL;
    }
    g_autooff_dialog_showing = 0;
    memset(g_autooff_options, 0, sizeof(g_autooff_options));

    // 删除恢复出厂设置对话框
    if(g_factory_reset_dialog != NULL)
    {
        lv_obj_del(g_factory_reset_dialog);
        g_factory_reset_dialog = NULL;
    }
    g_factory_reset_dialog_showing = 0;
    memset(g_factory_reset_options, 0, sizeof(g_factory_reset_options));

    // 确保菜单项在输入组中
    add_menu_items_to_group();

    os_printf("【SettingPage】对话框清理完成\r\n");
}

// 返回按键处理
void ui_event_settingPage(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    uint32_t *key_val = (uint32_t *)e->param;

    // 处理按键事件
    if (event_code == USER_KEY_EVENT)
    {
        switch (*key_val)
        {
        case AD_UP:
            // 如果版本对话框正在显示，关闭对话框
            if(g_version_dialog_showing)
            {
                lv_obj_add_flag(g_version_dialog, LV_OBJ_FLAG_HIDDEN);
                g_version_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果自动关机对话框正在显示，在选项间导航
            if(g_autooff_dialog_showing)
            {
                if(g_autooff_option_index > 0)
                    --g_autooff_option_index;
                else
                    g_autooff_option_index = 3;  // 循环到最后一项

                os_printf("【SettingAutoOff】向上导航，当前选项: %d\r\n", g_autooff_option_index);
                refresh_autooff_option_highlight();
                break;
            }

            // 如果音量对话框正在显示，增加音量
            if(g_volume_dialog_showing)
            {
                if(camSetParam.volumeSet < 10)
                {
                    camSetParam.volumeSet++;
                    os_printf("【SettingVolume】音量增加: %d\r\n", camSetParam.volumeSet);
                    refresh_volume_level_display();
                    volume_adjust(camSetParam.volumeSet);
                }
                break;
            }

            // 如果语言对话框正在显示，在语言选项间导航
            if(g_language_dialog_showing)
            {
                if(g_language_option_index > 0)
                    --g_language_option_index;
                else
                    g_language_option_index = 1;  // 循环到最后一项

                os_printf("【SettingLanguage】向上导航，当前选项: %d\r\n", g_language_option_index);
                refresh_language_option_highlight();
                break;
            }

            // 如果恢复出厂设置对话框正在显示，在选项间导航
            if(g_factory_reset_dialog_showing)
            {
                if(g_factory_reset_option_index > 0)
                    --g_factory_reset_option_index;
                else
                    g_factory_reset_option_index = 1;  // 循环到最后一项

                os_printf("【恢复出厂】向上导航，当前选项: %d\r\n", g_factory_reset_option_index);
                refresh_factory_reset_option_highlight();
                break;
            }

            // 向上导航
            if (camera_gvar.setting_list_index > 0)
                --camera_gvar.setting_list_index;
            else
                camera_gvar.setting_list_index = 4;  // 循环到最后一项

            // 设置立即刷新标志
            camera_gvar.immediately_reflash_flag = 1;
            break;

        case AD_DOWN:
            // 如果版本对话框正在显示，关闭对话框
            if(g_version_dialog_showing)
            {
                lv_obj_add_flag(g_version_dialog, LV_OBJ_FLAG_HIDDEN);
                g_version_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果自动关机对话框正在显示，在选项间导航
            if(g_autooff_dialog_showing)
            {
                if(g_autooff_option_index < 3)
                    ++g_autooff_option_index;
                else
                    g_autooff_option_index = 0;  // 循环到第一项

                os_printf("【SettingAutoOff】向下导航，当前选项: %d\r\n", g_autooff_option_index);
                refresh_autooff_option_highlight();
                break;
            }

            // 如果音量对话框正在显示，减少音量
            if(g_volume_dialog_showing)
            {
                if(camSetParam.volumeSet > 0)
                {
                    camSetParam.volumeSet--;
                    os_printf("【SettingVolume】音量减少: %d\r\n", camSetParam.volumeSet);
                    refresh_volume_level_display();
                    volume_adjust(camSetParam.volumeSet);
                }
                break;
            }

            // 如果语言对话框正在显示，在语言选项间导航
            if(g_language_dialog_showing)
            {
                if(g_language_option_index < 1)
                    ++g_language_option_index;
                else
                    g_language_option_index = 0;  // 循环到第一项

                os_printf("【SettingLanguage】向下导航，当前选项: %d\r\n", g_language_option_index);
                refresh_language_option_highlight();
                break;
            }

            // 如果恢复出厂设置对话框正在显示，在选项间导航
            if(g_factory_reset_dialog_showing)
            {
                if(g_factory_reset_option_index < 1)
                    ++g_factory_reset_option_index;
                else
                    g_factory_reset_option_index = 0;  // 循环到第一项

                os_printf("【恢复出厂】向下导航，当前选项: %d\r\n", g_factory_reset_option_index);
                refresh_factory_reset_option_highlight();
                break;
            }

            // 向下导航
            if (camera_gvar.setting_list_index < 4)
                ++camera_gvar.setting_list_index;
            else
                camera_gvar.setting_list_index = 0;  // 循环到第一项

            // 设置立即刷新标志
            camera_gvar.immediately_reflash_flag = 1;
            break;

        case AD_PRESS:
            os_printf("【SettingPage】AD_PRESS（确认键）按下，setting_list_index=%d\r\n", camera_gvar.setting_list_index);

            // 如果版本对话框正在显示，关闭对话框
            if(g_version_dialog_showing)
            {
                lv_obj_add_flag(g_version_dialog, LV_OBJ_FLAG_HIDDEN);
                g_version_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果自动关机对话框正在显示，确认选择
            if(g_autooff_dialog_showing)
            {
                os_printf("【SettingAutoOff】确认选择: %d\r\n", g_autooff_option_index);
                apply_autooff_change();

                // 关闭对话框
                lv_obj_add_flag(g_autooff_dialog, LV_OBJ_FLAG_HIDDEN);
                g_autooff_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果音量对话框正在显示，确认音量设置
            if(g_volume_dialog_showing)
            {
                os_printf("【SettingVolume】确认音量设置: %d\r\n", camSetParam.volumeSet);
                apply_volume_change();

                // 关闭音量对话框
                lv_obj_add_flag(g_volume_dialog, LV_OBJ_FLAG_HIDDEN);
                g_volume_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果语言对话框正在显示，确认选择语言
            if(g_language_dialog_showing)
            {
                os_printf("【SettingLanguage】确认选择语言: %d\r\n", g_language_option_index);
                apply_language_change(g_language_option_index);

                // 关闭语言对话框
                lv_obj_add_flag(g_language_dialog, LV_OBJ_FLAG_HIDDEN);
                g_language_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果恢复出厂设置对话框正在显示，确认选择
            if(g_factory_reset_dialog_showing)
            {
                os_printf("【恢复出厂】确认选择: %d\r\n", g_factory_reset_option_index);

                if(g_factory_reset_option_index == 1) {
                    // 用户选择"确认"
                    os_printf("【恢复出厂】用户确认恢复出厂设置\n");

                    // 关闭对话框
                    lv_obj_add_flag(g_factory_reset_dialog, LV_OBJ_FLAG_HIDDEN);
                    g_factory_reset_dialog_showing = 0;

                    // 执行恢复出厂设置
                    factory_reset_execute();
                    os_printf("【恢复出厂】设置已恢复，3秒后重启系统...\n");

                    // 延迟3秒后重启系统（确保所有操作完成）
                    os_sleep_ms(3000);
                    system_reboot_normal_mode();  // 设置正常重启模式
                    mcu_reset();                  // 执行MCU重启
                } else {
                    // 用户选择"取消"
                    os_printf("【恢复出厂】用户取消操作\n");

                    // 关闭对话框
                    lv_obj_add_flag(g_factory_reset_dialog, LV_OBJ_FLAG_HIDDEN);
                    g_factory_reset_dialog_showing = 0;
                    add_menu_items_to_group();  // 重新添加菜单项到输入组
                }
                break;
            }

            // 确认选择 - 执行选中项的功能
            if(setting_items[camera_gvar.setting_list_index] != NULL)
            {
                lv_obj_t *target = setting_items[camera_gvar.setting_list_index];
                uint32_t item_idx = (uint32_t)lv_obj_get_user_data(target);

                os_printf("【SettingPage】选中项: item_idx=%d\r\n", item_idx);

                // 根据索引执行相应的设置功能
                switch(item_idx)
                {
                    case 0: // 语言
                        os_printf("【SettingPage】触发：语言设置\r\n");
                        show_language_dialog();
                        break;
                    case 1: // 光度（自动关机）
                        os_printf("【SettingPage】触发：自动关机设置\r\n");
                        show_autooff_dialog();
                        break;
                    case 2: // 固件版本
                        os_printf("【SettingPage】触发：版本信息\r\n");
                        show_version_dialog();
                        break;
                    case 3: // 恢复出厂设置
                        os_printf("【SettingPage】触发：恢复出厂设置\r\n");
                        // 显示恢复出厂设置确认对话框
                        show_factory_reset_dialog();
                        break;
                    case 4: // 音量
                        os_printf("【SettingPage】触发：音量设置\r\n");
                        show_volume_dialog();
                        break;
                    default:
                        os_printf("【SettingPage】未知项索引: %d\r\n", item_idx);
                        break;
                }
            } else {
                os_printf("【SettingPage】错误：setting_items[%d] 为 NULL\r\n", camera_gvar.setting_list_index);
            }
            break;

        case KEY_BACK:
        case AD_D:
            // 如果恢复出厂设置对话框正在显示，关闭对话框并返回设置列表
            if(g_factory_reset_dialog_showing && g_factory_reset_dialog != NULL)
            {
                os_printf("【恢复出厂】D键关闭对话框\r\n");
                lv_obj_add_flag(g_factory_reset_dialog, LV_OBJ_FLAG_HIDDEN);
                g_factory_reset_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果自动关机对话框正在显示，关闭对话框
            if(g_autooff_dialog_showing && g_autooff_dialog != NULL)
            {
                os_printf("【SettingAutoOff】D键关闭对话框\r\n");
                lv_obj_add_flag(g_autooff_dialog, LV_OBJ_FLAG_HIDDEN);
                g_autooff_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果音量对话框正在显示，关闭对话框并返回设置列表
            if(g_volume_dialog_showing && g_volume_dialog != NULL)
            {
                os_printf("【SettingVolume】D键关闭音量对话框，恢复原音量: %d -> %d\r\n", camSetParam.volumeSet, camSetParam.volumeSet);
                // 音量已经在调节时实时应用，这里只需关闭对话框
                lv_obj_add_flag(g_volume_dialog, LV_OBJ_FLAG_HIDDEN);
                g_volume_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果语言对话框正在显示，关闭对话框并返回设置列表
            if(g_language_dialog_showing && g_language_dialog != NULL)
            {
                os_printf("【SettingLanguage】D键关闭语言对话框\r\n");
                lv_obj_add_flag(g_language_dialog, LV_OBJ_FLAG_HIDDEN);
                g_language_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 如果版本对话框正在显示，关闭对话框并返回设置列表
            if(g_version_dialog_showing && g_version_dialog != NULL)
            {
                os_printf("【SettingVersion】D键关闭对话框\r\n");
                lv_obj_add_flag(g_version_dialog, LV_OBJ_FLAG_HIDDEN);
                g_version_dialog_showing = 0;
                add_menu_items_to_group();  // 重新添加菜单项到输入组
                break;
            }

            // 对话框未显示，返回主页
            // 先清理所有对话框，避免遗留对象
            cleanup_all_dialogs();
            lv_page_select(PAGE_HOME);
            break;

        default:
            break;
        }
    }
}

void ui_settingPage_screen_init(void)
{
    os_printf("## ui_settingPage_screen_init: Creating settings page\r\n");

    // 清理所有可能存在的旧对话框对象（防止多次进入页面时的对象冲突）
    cleanup_all_dialogs();

    // ========== 创建页面 ==========
    ui_settingPage = lv_obj_create(lv_scr_act());
    lv_obj_set_size(ui_settingPage, lv_pct(100), lv_pct(100));
    lv_obj_clear_flag(ui_settingPage, LV_OBJ_FLAG_SCROLLABLE);

    // 页面背景：黑色
    lv_obj_set_style_bg_color(ui_settingPage, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(ui_settingPage, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ui_settingPage, 0, 0);
    lv_obj_set_style_pad_all(ui_settingPage, 0, 0);
    lv_obj_set_style_radius(ui_settingPage, 0, 0);

    lv_obj_set_style_text_font(ui_settingPage, &alifangyuan16, 0);
    curPage_obj = ui_settingPage;

    // 绑定事件 - 使用通用事件处理器
    lv_obj_add_event_cb(ui_settingPage, event_handler, LV_EVENT_ALL, NULL);

    // ========== 1. 创建"设置"标题图片（上方） ==========
    lv_obj_t *title_img = lv_img_create(ui_settingPage);
    lv_img_set_src(title_img, &settingword);

    // 设置标题图片背景为透明
    lv_obj_set_style_bg_opa(title_img, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(title_img, 0, 0);

    // 标题居中显示，并设置 Y 位置为顶部偏下一些
    lv_obj_align(title_img, LV_ALIGN_TOP_MID, 0, 20);  // 对齐方式，X偏移0，Y偏移20px

    // ========== 2. 创建白色容器（标题下方） ==========
    lv_obj_t *list_container = lv_obj_create(ui_settingPage);

    // 容器尺寸
    lv_obj_set_size(list_container, 222, 180);

    // 容器样式：白色背景，黄色边框，圆角
    lv_obj_set_style_bg_color(list_container, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(list_container, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(list_container, 15, 0);
    lv_obj_set_style_border_width(list_container, 3, 0);
    lv_obj_set_style_border_color(list_container, lv_color_hex(0xFFD700), 0);  // 金黄色边框
    lv_obj_set_style_pad_all(list_container, 0, 0);
    lv_obj_clear_flag(list_container, LV_OBJ_FLAG_SCROLLABLE);

    // 容器对齐：顶部中间，Y偏移70px（在标题下方）
    lv_obj_align(list_container, LV_ALIGN_TOP_MID, 0, 70);

    // ========== 创建自定义列表 ==========
    // 图标资源数组（正常状态）
    const lv_img_dsc_t *setting_icons[] = {
        &iconMenuLanguage,  // 语言
        &iconMenuSoff,      // 光度
        &iconMenuVersion,   // 固件版本
        &iconMenuFormat,    // 恢复出厂设置
        &iconMenuVolume     // 音量
    };

    // 菜单项文本索引（对应 ui_language_switch 数组）
    const int setting_text_indices[] = {
        LANGUAGE_STR,       // 语言
        XN_AUTOOFF_STR,     // 光度（原"亮度"，但字体无"亮"字）
        XN_VERSION_STR,     // 固件版本
        XN_DEFAULTSET_STR,  // 恢复出厂
        XN_VOLUME_STR       // 音量
    };

    // 注意：list_container 已经在上面创建并定位好了
    // 直接创建菜单项即可

    // 初始化列表项数组
    for(int i = 0; i < 5; i++)
        setting_items[i] = NULL;

    // 创建每个菜单项
    for(int i = 0; i < 5; i++)
    {
        // 创建菜单项容器
        lv_obj_t *item = lv_obj_create(list_container);

        // 保存到数组中，用于后续焦点管理
        setting_items[i] = item;
        lv_obj_set_size(item, lv_pct(100), 32);  // 每项高度 32px
        lv_obj_set_pos(item, 0, i * 33);  // 手动定位，每项间隔 33px
        lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);

        // 默认样式：透明背景
        lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(item, 0, 0);
        lv_obj_set_style_pad_all(item, 4, 0);
        lv_obj_set_style_radius(item, 0, 0);

        // 聚焦样式：明显的黄色背景 + 边框
        lv_obj_set_style_bg_color(item, lv_color_hex(0xFFE066), LV_STATE_FOCUSED);
        lv_obj_set_style_bg_opa(item, LV_OPA_COVER, LV_STATE_FOCUSED);
        lv_obj_set_style_radius(item, 8, LV_STATE_FOCUSED);
        lv_obj_set_style_border_width(item, 2, LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(item, lv_color_hex(0xFFD700), LV_STATE_FOCUSED);

        // 按下样式：更深的金黄色
        lv_obj_set_style_bg_color(item, lv_color_hex(0xFFD700), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(item, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_transform_zoom(item, 256, LV_STATE_PRESSED);  // 轻微放大效果

        // 设置 Flex 布局（水平排列）
        lv_obj_set_layout(item, LV_LAYOUT_FLEX);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        // 1. 左侧图标
        lv_obj_t *icon = lv_img_create(item);
        lv_img_set_src(icon, setting_icons[i]);

        // 设置图标尺寸：每个图标按照其实际尺寸显示
        if(i == 0)  // iconMenuLanguage - 语言图标
            lv_obj_set_size(icon, 17, 24);
        else if(i == 1)  // iconMenuSoff - 光度图标
            lv_obj_set_size(icon, 25, 26);
        else if(i == 2)  // iconMenuVersion - 固件版本图标
            lv_obj_set_size(icon, 24, 24);
        else if(i == 3)  // iconMenuFormat - 恢复出厂设置图标
            lv_obj_set_size(icon, 24, 24);
        else if(i == 4)  // iconMenuVolume - 音量图标
            lv_obj_set_size(icon, 25, 25);
        else
            lv_obj_set_size(icon, 24, 24);

        // 设置图标样式，确保正确对齐
        lv_obj_set_style_pad_all(icon, 0, 0);
        lv_obj_set_style_bg_color(icon, lv_color_hex(0xFFFFFF), 0);  // 白色背景（透明图标会显示容器背景色）
        lv_obj_set_style_bg_opa(icon, LV_OPA_TRANSP, 0);  // 背景透明，显示图标原始颜色
        lv_obj_set_style_border_width(icon, 0, 0);
        // 设置图标居中对齐
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 0, 0);

        // 2. 中间文字标签 - 使用多语言数组
        lv_obj_t *label = lv_label_create(item);
        lv_label_set_text(label, (const char *)ui_language_switch[camSetParam.languageType][setting_text_indices[i]]);
        lv_obj_set_style_text_color(label, lv_color_hex(0x333333), LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(label, lv_color_hex(0x000000), LV_STATE_FOCUSED);
        lv_obj_set_style_text_color(label, lv_color_hex(0x000000), LV_STATE_PRESSED);
        lv_obj_set_flex_grow(label, 1);
        lv_obj_set_style_pad_left(label, 8, 0);

        // 设置索引用于事件处理（用于AD_PRESS按键获取索引）
        lv_obj_set_user_data(item, (void *)(uintptr_t)i);

        // 将菜单项添加到输入设备组，使其可以接收键盘事件
        if(setting_group != NULL) {
            lv_group_add_obj(setting_group, item);
        }
    }

    // 初始化索引并设置刷新标志，让第一项显示选中状态
    camera_gvar.setting_list_index = 0;
    camera_gvar.immediately_reflash_flag = 1;

    os_printf("## ui_settingPage_screen_init: Settings page created successfully\r\n");
}

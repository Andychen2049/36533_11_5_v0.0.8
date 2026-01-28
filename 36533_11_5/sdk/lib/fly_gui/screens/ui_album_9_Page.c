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

#include "keyScan.h"
#include "../lvgl.h"
#include "ui_language.h"
#include "fly_demo.h"
#include "clock_app.h"
#include "lib/lcd/lcd.h"

extern Vpp_stream photo_msg;
extern lcd_msg lcd_info;
extern volatile vf_cblk g_vf_cblk;
extern gui_msg gui_cfg;

extern Vpp_stream photo_msg;
extern lcd_msg lcd_info;
extern volatile vf_cblk g_vf_cblk;
extern gui_msg gui_cfg;

typedef struct {
   // struct os_mutex lock;
    lv_img_dsc_t  dsc;
    lv_obj_t * img;
	lv_obj_t * panel;
} _lv_album_dis;

_lv_album_dis  albumDis[9] ;

uint8_t album_state =0;
uint8_t album_focus =0;
FileNode *search_results[9];
FileNode *next_index_node=NULL;
FileNode *prev_index_node=NULL;
FileNode *cur_index_node=NULL;

extern uint8_t now_show_photos_num ;
uint8_t update_next_9_to_list(void);
uint8_t update_prev_9_to_list(void);
extern uint8_t no_flush_flag;
uint8_t delete_photo_flag = 0;
extern uint8_t albums_photo_count;
uint8_t ablum_flash_num=0;
extern uint16_t *album_rgb_bufs[9];

extern   uint8_t photo_9_flush_start ;
extern uint8_t Force_refresh ;
void update_array_after_delete(void);


/****************************  DELET  ********************************/

//仅统计被删除节点之后的剩余节点数（J6→J5）
uint8_t get_link_remain_after_delete(FileNode *delete_node) {
    uint8_t count = 0;
    if (delete_node == NULL) {
        printf("## get_link_remain_after_delete 1111 \r\n");
        return 0;
    }

    FileNode *cursor = delete_node->prev; // 从被删节点的下一个旧节点开始（J6→J5）
    while (cursor != NULL) {
        count++;
        cursor = cursor->prev;
    }
    printf("## delet_name:%s,get_link=%d\n", delete_node->name, count);
    return count;
}

// 仅从被删节点的prev方向（J5~J0）获取n个补充节点
void get_nodes_after_delete(FileNode *delete_node, uint8_t n, FileNode **out_nodes) {
    uint8_t idx = 0;
    if (delete_node == NULL) {
        while (idx < n) {
            out_nodes[idx] = NULL;
            idx++;
        }
        return;
    }

    FileNode *cursor = delete_node->prev; // 从J5开始
    while (cursor != NULL && idx < n) {
        out_nodes[idx] = cursor;
        idx++;
        cursor = cursor->prev;
    }
    // 不足n个时置空
    while (idx < n) {
        out_nodes[idx] = NULL;
        idx++;
    }
}


// ========== 统计delete_node前面的更新节点数 ==========
uint8_t get_link_remain_before_delete(FileNode *delete_node) {
    uint8_t count = 0;
    if (delete_node == NULL) {
        printf("## get_link_remain_before_delete 1111 \r\n");
        return 0;
    }

    // 遍历方向：delete_node → 更晚拍摄的节点（J6→J7→J8→J9→J10→J18）
    FileNode *cursor = delete_node->next;
    while (cursor != NULL) {
        count++;
        cursor = cursor->next;
    }
    printf("## delet_name:%s,before_link=%d \r\n", delete_node->name, count);
    return count;
}

// ========== 获取delete_node前面的更新节点 ==========
void get_nodes_before_delete(FileNode *delete_node, uint8_t n, FileNode **out_nodes) {
    uint8_t idx = 0;
    if (delete_node == NULL) {
        while (idx < n) {
            out_nodes[idx] = NULL;
            idx++;
        }
        return;
    }

    // 步骤1：先收集所有前置更新节点（旧→新：J7→J8→...→J18）
    FileNode *temp_nodes[9] = {NULL};
    FileNode *cursor = delete_node->next;
    while (cursor != NULL && idx < 9) { // 最多收集9个
        temp_nodes[idx] = cursor;
        idx++;
        cursor = cursor->next;
    }

    // 步骤2：反转数组（新→旧：J18→J17→...→J7），放入out_nodes
    uint8_t real_count = idx; // 实际收集到的节点数
    for (idx = 0; idx < n; idx++) {
        if (idx < real_count) {
            out_nodes[idx] = temp_nodes[real_count - 1 - idx]; // 反转核心逻辑
        } else {
            out_nodes[idx] = NULL;
        }
    }
}

// 主动刷新相册当前页面（删除/翻页后通用）
void refresh_album_page(uint8_t delete_index) {
	if((albums_photo_count!=0)&&(album_state!=0)){
        printf("## refresh_album_page 1111 !!!!\r\n");
		printf("album_state:%d  delete_index :%d albums_photo_count:%d \r\n",album_state,delete_index,albums_photo_count);		
        return;
    }

    //变量定义
    FileNode *deleted_node = search_results[delete_index]; 			// 被删节点：J6（delete_index=focus=4）
    uint8_t pre_count = delete_index;                      			// 前序保留数：4（J10/J9/J8/J7）
    uint8_t remain_after_delete = get_link_remain_after_delete(deleted_node); // J5~J0剩余：2（J5/J4）
    uint8_t target_fill_count = 9 - pre_count;                   	// 凑9张需要填充的数量（动态计算：9-4=5）
    FileNode *fill_nodes[9] = {NULL};                            	// 动态存储节点，最大9个
    uint8_t new_albums_count = 0;                                	// 最终显示数量（动态）

    // 步骤1：动态获取需要填充的节点（数量=需要填充的数量）
    get_nodes_after_delete(deleted_node, target_fill_count, fill_nodes);


	// 步骤2：分场景处理
	// 场景A：J5~J0剩余数 ≥ 凑9张需要的数量 → 显示9张
    if (remain_after_delete >= target_fill_count) {
        new_albums_count = 9;
        // 动态填充：循环次数=target_fill_count，
        for (int i = 0; i < target_fill_count; i++) {
            search_results[pre_count + i] = fill_nodes[i];
        }
        printf("## target_fill_count:%d,pre_count:%d个\n", target_fill_count, pre_count);
    }
	// 场景B：J5~J0剩余数 < 凑9张需要的数量 → 显示实际数量，剩余置空
    else {
        new_albums_count = pre_count + remain_after_delete; // 动态计算显示数量（如4+2=6）
        // 动态填充：循环次数=remain_after_delete（如2），仅填充实际存在的节点
        for (int i = 0; i < remain_after_delete; i++) {
            search_results[pre_count + i] = fill_nodes[i];
        }
        // 动态置空：从实际显示数量到9的位置，全部置空（无固定结束值）
        for (int i = new_albums_count; i < 9; i++) {
            search_results[i] = NULL;
        }
        printf("## remain_after_delete:%d,new_albums_count:%d\n", remain_after_delete, new_albums_count);
    }


    // ========== 当new_albums_count==0时，遍历加载delete_index前的更新节点（如J6->11） ==========
    if (new_albums_count == 0 && deleted_node != NULL) {
        printf("## refresh_album_page 2222 !!!!\r\n");
        // 统计delete_node前面的更新节点数（如J6→J7→J8→J9→J10→J11）
        uint8_t remain_before_delete = get_link_remain_before_delete(deleted_node);
        FileNode *before_nodes[9] = {NULL};
        
        // 获取这些更新节点（最多9个）
        get_nodes_before_delete(deleted_node, 9, before_nodes);
        
        // 重新计算显示数量（最多9张）
        new_albums_count = remain_before_delete > 9 ? 9 : remain_before_delete;
        
        // 填充前面的更新节点（优先显示更新的，如J11→J10→J9...）
        for (int i = 0; i < new_albums_count; i++) {
            search_results[i] = before_nodes[i];
        }
        // 剩余位置置空
        for (int i = new_albums_count; i < 9; i++) {
            search_results[i] = NULL;
        }
        printf("## remain_before_delete:%d,new_albums_count:%d \r\n", remain_before_delete, new_albums_count);
    }

    // 步骤3：动态适配焦点
    if (new_albums_count  == 0) {
        album_focus = 0;
        cur_index_node = search_results[album_focus];
		lv_obj_add_flag( albumDis[0].img, LV_OBJ_FLAG_HIDDEN );
    } else if (delete_index < new_albums_count) {
        album_focus = delete_index; // 焦点仍在原位置（如4）
        cur_index_node = search_results[album_focus];
    } else {
        album_focus = new_albums_count - 1; // 动态取最后有效索引
        cur_index_node = search_results[album_focus];
    }

	// 步骤4：更新页面状态
    albums_photo_count = new_albums_count;
    next_index_node = (new_albums_count > 0) ? search_results[0] : NULL;
    prev_index_node = (new_albums_count > 0) ? search_results[new_albums_count - 1] : NULL;


	// update  index_node
	// camera_gvar.album_filenums=scan_album_files();
	// album_cur_selected = album_list_tail;
	// album_search_prev_9(search_results,album_cur_selected,1,9);

    printf("## new_albums_count:%d,album_focus:%d,cur_index_node->name%s\n", 
           new_albums_count, album_focus, cur_index_node ? cur_index_node->name : "NULL");
    printf("## page search_results \r\n");
    for (int i = 0; i < 9; i++) { // 遍历全部9个位置（动态）
        if (search_results[i] != NULL) {
            printf("##   search_results[%d]:%s\n", i, search_results[i]->name);
        } else {
            printf("##   search_results[%d]:NULL\n", i);
        }
    }

}
/****************************  DELET  ********************************/




void ui_event_albumPage_9_flash(lv_event_t * e){
	uint8_t name[16];
	uint32_t* key_val = (uint32_t*)e->param;
	struct lcdc_device *lcd_dev;
	lcd_dev = (struct lcdc_device *)dev_get(HG_LCDC_DEVID);
	lv_event_code_t code = lv_event_get_code(e);

	printf("ui_event_albumPage_9_flash  *key_val:%d album_state :%d\r\n",*key_val,album_state);

	if(code==USER_KEY_EVENT)
	{
		switch(*key_val)
		{
			case AD_RIGHT:
					if(album_state==0)
					{
						os_printf("## now_show_photos_num=%d\n",now_show_photos_num);
						if((album_focus<8) && ((album_focus<(now_show_photos_num-1) || now_show_photos_num==9))){
							// 焦点右移，未翻页
							album_focus++;
							// cur_index_node指向新焦点对应的节点
							cur_index_node = search_results[album_focus];
						}
							
						else{//焦点到末尾，触发翻页
							next_show_9files();
							// 翻页后album_focus=0，cur_index_node指向新页面第一个节点
							if (albums_photo_count > 0) { // 确保search_results[0]有效
								cur_index_node = search_results[0];
							} else {
								cur_index_node = search_results[album_focus]; // 无文件时置空，避免空指针
							}	
						}
	
							
						os_printf("## KEY_FOCUS_right=%d\n",album_focus);
					}else{
						os_printf("## KEY_FOCUS_right=%d %d\n",album_focus,__LINE__);

					}
			break;
			
			case AD_LEFT: 
				if(album_state==0)
				{
					if(album_focus){
						album_focus--;
						// album_prev_file();
						// 焦点左移，更新cur_index_node为新焦点对应的节点
						cur_index_node = search_results[album_focus];	
					}else{
						uint8_t focus_tail_flag = 0;
						if(search_results[0] != album_list_tail){
							focus_tail_flag = 1;
						}
						prev_show_9files();
						// if (focus_tail_flag)
						// {
						// 	album_focus = 8;
						// 	focus_tail_flag = 0;
						// }
						if(albums_photo_count > 0) { // 确保当前页有文件
								if (focus_tail_flag)
								{
									album_focus = (albums_photo_count > 8) ? 8 : (albums_photo_count - 1);
									cur_index_node = search_results[album_focus];
								} else {
									// flag=0：焦点保持0，指向新页面第一个节点
									album_focus = 0;
									cur_index_node = search_results[0];
								}	
							}else{
								// 无文件时置空，避免空指针访问
								cur_index_node = NULL;
								album_focus = 0;		
							}
 							focus_tail_flag = 0;			
        				if (cur_index_node) {
            				os_printf("## album_focus:%d,cur_index_node name:%s\n",album_focus, cur_index_node->name);
        				}
					}
					os_printf("## KEY_FOCUS_left=%d album_cur_selected->name:%s\n",album_focus,album_cur_selected->name);
				}else{
					os_printf("## KEY_FOCUS_left=%d %d\n",album_focus,__LINE__);	
				}
				
								
			break;
			
			case AD_DOWN:
			os_printf("## KEY_FOCUS_down=%d album_state :%d\n",album_focus,album_state);
				if (album_state == 1)
				// {
				// 	if((album_focus<8)&& (album_focus<(now_show_photos_num-1))){
				// 			album_focus++;
				// 	}else {
				// 		if(!update_next_9_to_list())
				// 		break;
				// 		else
				// 		no_flush_flag = 1;
				// 	}
				// 		album_cur_selected=search_results[album_focus];
						
				// 		#if FLASH_FATFS_ENABLE
				// 			sprintf((char *)name_rec_photo,"%s%s","FLASH:/MSG/",album_cur_selected->name);
				// 		#else
				// 			sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
				// 		#endif
				// 		if(album_cur_selected->filetype==FT_JPEG)
				// 		{
				// 			printf("!!!!!!!!!!!!name_rec_photo:%s \r\n",name_rec_photo);
				// 			printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
				// 			album_file_preview(name_rec_photo,album_cur_selected->filetype);
				// 		}
						
					
				// }else{
				// 	next_show_9files();
				// }
				
					
			break;

			case AD_UP:
			os_printf("## KEY_FOCUS_up=%d   album_state :%d albums_photo_count:%d\n",album_focus,album_state,albums_photo_count);
				// if (album_state == 1)
				// {
				// 	if(album_focus){
				// 			album_focus--;
				// 	}else {
				// 		if(!update_prev_9_to_list())
				// 		break;
				// 		else
				// 		no_flush_flag = 1;
				// 	}
				// 		album_cur_selected=search_results[album_focus];

				// 		#if FLASH_FATFS_ENABLE
				// 			sprintf((char *)name_rec_photo,"%s%s","FLASH:/MSG/",album_cur_selected->name);
				// 		#else
				// 			sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
				// 		#endif
				// 		if(album_cur_selected->filetype==FT_JPEG)
				// 		{
				// 			printf("!!!!!!!!!!!!name_rec_photo:%s \r\n",name_rec_photo);
				// 			printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
				// 			album_file_preview(name_rec_photo,album_cur_selected->filetype);
				// 		}
						
					

				// }else{
				// 	prev_show_9files();	
				// }
			break;

			case KEY_CAMERA:
			case AD_PRESS:
			

				#if 1
				album_cur_selected=search_results[album_focus];
				printf("AD_PRESS album_cur_selected->filetype:%d album_state:%d\r\n",album_cur_selected->filetype,album_state);
				if(album_cur_selected->filetype==FT_JPEG)
				{
					// set  video p1  size
					if(album_state==0)

					{	
						lcdc_set_video_en(lcd_dev,0);
						jpg_dec_scale_del();
						set_lcd_photo1_config(SCALE_WIDTH,SCALE_HIGH,0);
						jpg_decode_scale_config((uint32)video_decode_mem);
						lcdc_set_video_en(lcd_dev,1);
						#if FLASH_FATFS_ENABLE
							sprintf((char *)name_rec_photo,"%s%s","FLASH:/MSG/",album_cur_selected->name);
						#else
							sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
						#endif
						
						// sprintf((char *)name_rec_photo,"%s%s","FLASH:MSG/",album_cur_selected->name);
						printf("!!!!!!!!!!!!name_rec_photo:%s  \r\n",name_rec_photo);
						printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
						album_file_preview(name_rec_photo,album_cur_selected->filetype);
						lcdc_set_osd_alpha(lcd_dev,0);
						
						album_state =1;
					}
					else
					{
							// if (no_flush_flag)
							// {
							// 	no_flush_flag = 0;
							// }
					
						//osd en  
						
						lcdc_set_video_en(lcd_dev,0);
						jpg_dec_scale_del();
						set_lcd_photo1_config(ALBUM_SUB_WIDTH,ALBUM_SUB_HEIGHT,0);
						jpg_decode_scale_config((uint32)video_decode_mem);
						lcdc_set_osd_alpha(lcd_dev,0x100);
						album_state =0;
					}

				}
				#else
				#if 1
				if(album_cur_selected->filetype==FT_AVI)
				{
					if(global_avi_exit){
						os_printf("replay\r\n\r\n");
						album_file_preview(name_rec_photo,album_cur_selected->filetype);
						os_sleep_ms(10);
					}
					global_avi_running ^= BIT(0);
				}
				#else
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
				#endif
			break;
case AD_A:
			case KEY_RECORD:
			case KEY_DELECT:
				#if !FLASH_FATFS_ENABLE
				if(camera_gvar.sd_online==0)
					break;
				#endif
				if((global_avi_running)&&(album_cur_selected->filetype==FT_AVI))
				{
					global_avi_running=0;
					os_sleep_ms(10);
				}
				// album_cur_selected=search_results[album_focus];
				// delete_photo_flag =1;
				// photo_9_flush_start = album_focus ;//删除后需要刷新的图片的第一个索引
				// print_album_list();
				// for (int i = 0; i < 9; i++) {
				// 	printf("##KEY_DELECT %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
				// }
				// if (delete_selected_file() == 3)
				// {
				// 	Force_refresh = 1;
				// }
				// 	#if FLASH_FATFS_ENABLE
				// 		sprintf((char *)name_rec_photo,"%s%s","FLASH:/MSG/",album_cur_selected->name);
				// 		printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
							
				// 		 update_array_after_delete();

				// 		print_album_list();

				// 		printf("camera_gvar.page_cur:%d  albums_photo_count :%d no_flush_flag:%d \r\n",camera_gvar.page_cur,albums_photo_count,no_flush_flag);
						
				// 	#else
				// 		sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
				// 		printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
							
				// 		next_show_9files()	;	
				// 		print_album_list();
				// 		printf("camera_gvar.page_cur:%d  albums_photo_count :%d no_flush_flag:%d \r\n",camera_gvar.page_cur,albums_photo_count,no_flush_flag);
				// 	#endif
				if(album_state==0)
				{
					// 校验当前节点是否有效
					if(cur_index_node == NULL){
						printf("## cur_index_node == NULL\n");
						break;
					}	
					// 执行删除（关键：先赋值album_cur_selected为当前焦点节点）
					uint8_t delete_index = album_focus; // 记录当前删除的索引
					album_cur_selected = cur_index_node;		
					printf("## cur_index_node =%s\r\n",cur_index_node->name);
					delete_selected_file();

					// 刷新当前页面
					refresh_album_page(delete_index);
					// printf("## 22album_list_head =%s\r\n",album_list_head->name);
					// print_album_list();
					break;
				}else{
					printf("## KEY_DELECT2222\n");
					break;
				}
				
				#if 0
					if (album_cur_selected)
					{
						//prevp_AnimationStart();
						
						sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
						
						printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
						album_file_preview(name_rec_photo,album_cur_selected->filetype);
						lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);

					}
				#endif
					
			break;
			
			case KEY_FORMAT_SD:
				// if((camera_gvar.sd_online==0)||camera_gvar.notice_anim_times)
				// 	break;

				// lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 开始#");
				// noticeAnimationStart(255);
				// if(FR_OK==format_sdcard())
				// {
				// 	// success	
				// 	lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 成功#");
				// 	noticeAnimationStart(2);
				// }
				// else
				// {
				// 	//failed 
				// 	lv_label_set_text(ui_dialogContent,"SD卡 格式化 #ff0088 失败#");
				// 	noticeAnimationStart(2);
				// }
			break;

			case AD_D:
			case KEY_BACK:
			global_avi_exit = 1;
			if (album_state)
			{
				lcdc_set_osd_alpha(lcd_dev,0x100);
				lcdc_set_video_en(lcd_dev,0);
				jpg_dec_scale_del();
				set_lcd_photo1_config(ALBUM_SUB_WIDTH,ALBUM_SUB_HEIGHT,0);
				jpg_decode_scale_config((uint32)video_decode_mem);
				
				album_state =0;
				
			}os_sleep_ms(10);
			
			lv_page_select(PAGE_HOME);
			break;
			
			case KEY_BROWSE:
			global_avi_exit = 1;
			lv_page_select(PAGE_CAMERA);
			break;

			case KEY_POWEROFF:
			global_avi_exit = 1;
			lv_page_select(PAGE_POWEROFF);
			break;


			default:
			break;
		}
	}
	
}

void ui_albumPage_9_flash_screen_init(){
os_printf("ui_albumPage_screen_init!!!\r\n");
	static lv_style_t albumPageStyle;

	album_group = lv_group_create();
	lv_indev_set_group(indev_keypad, album_group);
	group_cur = album_group;

	lv_style_reset(&albumPageStyle);
	lv_style_init(&albumPageStyle);
	lv_style_set_width(&albumPageStyle, lv_obj_get_width(lv_scr_act()));
	lv_style_set_height(&albumPageStyle, lv_obj_get_height(lv_scr_act()));
	lv_style_set_bg_color(&albumPageStyle, lv_color_hex(0xFF0000));	
	//lv_style_set_bg_opa(&albumPageStyle, 0);	
	lv_style_set_shadow_color(&albumPageStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_border_width(&albumPageStyle, 0);
	// lv_style_set_outline_color(&menuPanelStyle, lv_color_make(0x00, 0x00, 0x00));
	lv_style_set_pad_top(&albumPageStyle, 0);
	lv_style_set_pad_bottom(&albumPageStyle, 0);
	lv_style_set_pad_left(&albumPageStyle,  0);
 	lv_style_set_pad_right(&albumPageStyle, 0);
	lv_style_set_radius(&albumPageStyle,0);

// // 1. 创建一个基础对象，它默认就是一个矩形
//     lv_obj_t * red_block = lv_obj_create(lv_scr_act());

//     // 2. 设置它的大小
//     lv_obj_set_size(red_block, lv_obj_get_width(lv_scr_act()),  lv_obj_get_height(lv_scr_act()));

//     // 3. 将它居中显示
//     lv_obj_center(red_block);

//     // 4. 设置它的背景颜色为红色
//     //    LV_PART_MAIN 表示设置对象主体部分的颜色
//     lv_obj_set_style_bg_color(red_block, lv_color_hex(0xFF0000), LV_PART_MAIN);

//     // 5. (可选) 设置背景色完全不透明
//     lv_obj_set_style_bg_opa(red_block, LV_OPA_COVER, LV_PART_MAIN);

//     // 6. (可选) 去掉默认的边框，让它看起来更像一个纯粹的色块
//     lv_obj_set_style_border_width(red_block, 0, LV_PART_MAIN);
// 	lv_obj_set_flex_flow(red_block,LV_FLEX_FLOW_ROW_WRAP);
	


	ui_albumPage = lv_obj_create(lv_scr_act());
	lv_obj_clear_flag( ui_albumPage, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	curPage_obj = ui_albumPage;
	lv_obj_add_style(ui_albumPage, &albumPageStyle, 0);
	lv_obj_set_style_text_font(ui_albumPage, &ui_font_alimamaShuHei16, 0);

	lv_obj_add_event_cb(curPage_obj, event_handler, LV_EVENT_ALL, NULL);


	ui_albumTopBar = lv_obj_create(ui_albumPage);
	lv_obj_set_width( ui_albumTopBar, lv_pct(100));
	lv_obj_set_height( ui_albumTopBar, lv_pct(12));
	lv_obj_set_align( ui_albumTopBar, LV_ALIGN_TOP_MID );
	lv_obj_clear_flag( ui_albumTopBar, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_radius(ui_albumTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_bg_color(ui_albumTopBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(ui_albumTopBar, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_albumTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_albumTopBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_albumTopBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_albumTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_albumTopBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);

	// ui_aSdIconImg = lv_img_create(ui_albumTopBar);
	// lv_img_set_src(ui_aSdIconImg, &ui_img_img_icon32x32_sdicon_32x32_png);
	// lv_obj_set_width( ui_aSdIconImg, LV_SIZE_CONTENT);  /// 1
	// lv_obj_set_height( ui_aSdIconImg, LV_SIZE_CONTENT);   /// 1
	// lv_obj_set_x( ui_aSdIconImg, 32 );
	// lv_obj_set_y( ui_aSdIconImg, 0 );
	// lv_obj_add_flag( ui_aSdIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	// lv_obj_clear_flag( ui_aSdIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags

	// ui_aSdStaLabel = lv_label_create(ui_aSdIconImg);
	// lv_obj_set_width( ui_aSdStaLabel, LV_SIZE_CONTENT);  /// 1
	// lv_obj_set_height( ui_aSdStaLabel, LV_SIZE_CONTENT);   /// 1
	// lv_obj_set_align( ui_aSdStaLabel, LV_ALIGN_CENTER );
	// lv_label_set_text(ui_aSdStaLabel,LV_SYMBOL_OK); //"?"
	// lv_obj_set_style_text_color(ui_aSdStaLabel, lv_color_hex(0x05F80A), LV_PART_MAIN | LV_STATE_DEFAULT );
	// lv_obj_set_style_text_opa(ui_aSdStaLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	
	ui_aSdIconImg = lv_img_create(ui_albumTopBar);
	lv_img_set_src(ui_aSdIconImg, &iconSdc);
	lv_obj_set_width( ui_aSdIconImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_aSdIconImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_x( ui_aSdIconImg, 32 );
	lv_obj_set_y( ui_aSdIconImg, 0 );
	lv_obj_add_flag( ui_aSdIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_aSdIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags

	if(camera_gvar.sd_online)
		lv_obj_clear_flag(ui_aSdIconImg, LV_OBJ_FLAG_HIDDEN );   /// Flags 
	else
		lv_obj_add_flag(ui_aSdIconImg, LV_OBJ_FLAG_HIDDEN); 

#if 0
	ui_albumPrinterFlag = lv_img_create(ui_albumTopBar);
	lv_img_set_src(ui_albumPrinterFlag, &iconPrinter);
	lv_obj_set_width( ui_albumPrinterFlag, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_albumPrinterFlag, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_x( ui_albumPrinterFlag, -32 );
	lv_obj_set_y( ui_albumPrinterFlag, 0 );
	lv_obj_set_align( ui_albumPrinterFlag, LV_ALIGN_RIGHT_MID );
	lv_obj_add_flag( ui_albumPrinterFlag, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_albumPrinterFlag, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	//lv_obj_add_flag( ui_albumPrinterFlag, LV_OBJ_FLAG_HIDDEN );   /// Flags
#endif

#if 1
	ui_albumBatImg = lv_img_create(ui_albumTopBar);
	lv_img_set_src(ui_albumBatImg, ui_imgset_iconBat[get_batlevel()]);
	lv_obj_set_width( ui_albumBatImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_albumBatImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_albumBatImg, LV_ALIGN_RIGHT_MID );
	lv_obj_add_flag( ui_albumBatImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_albumBatImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
#else
	ui_aBatIconLabel = lv_label_create(ui_albumTopBar);
	lv_obj_set_width( ui_aBatIconLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_aBatIconLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_aBatIconLabel, LV_ALIGN_TOP_RIGHT );
	lv_label_set_text(ui_aBatIconLabel,LV_SYMBOL_BATTERY_1);//"?"
	lv_obj_set_style_text_color(ui_aBatIconLabel, lv_color_hex(0x4AA1FF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_aBatIconLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_aBatIconLabel, &lv_font_montserrat_22, LV_PART_MAIN| LV_STATE_DEFAULT);
#endif

	ui_albumIconImg = lv_img_create(ui_albumTopBar);
	lv_img_set_src(ui_albumIconImg, &iconFlagPlay);
	lv_obj_set_width( ui_albumIconImg, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_albumIconImg, LV_SIZE_CONTENT);   /// 1
	lv_obj_add_flag( ui_albumIconImg, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_albumIconImg, LV_OBJ_FLAG_SCROLLABLE );    /// Flags



	ui_albumBtmBar = lv_obj_create(ui_albumPage);
	lv_obj_set_width( ui_albumBtmBar, lv_pct(100));
	lv_obj_set_height( ui_albumBtmBar, lv_pct(12));
	lv_obj_set_align( ui_albumBtmBar, LV_ALIGN_BOTTOM_MID );
	lv_obj_clear_flag( ui_albumBtmBar, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_radius(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_bg_color(ui_albumBtmBar, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(ui_albumBtmBar, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_albumBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_albumBtmBar, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_albumBtmBar, 0, LV_PART_MAIN| LV_STATE_DEFAULT);

	ui_fileFormatLabel = lv_label_create(ui_albumBtmBar);
	lv_obj_set_width( ui_fileFormatLabel, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_fileFormatLabel, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_fileFormatLabel, LV_ALIGN_BOTTOM_LEFT );
	
	//lv_label_set_text(ui_fileFormatLabel,"MOV00003.AVI");
	#if 1
	if(camera_gvar.album_filenums)
	{
		lv_label_set_text(ui_fileFormatLabel,album_cur_selected->name);
	}
	else
		lv_label_set_text(ui_fileFormatLabel,"NULL");

	#else
	lv_label_set_text(ui_fileFormatLabel,ablumlist[camera_gvar.album_fileindex].name);
	#endif

	lv_obj_set_style_text_color(ui_fileFormatLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_fileFormatLabel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_text_font(ui_fileFormatLabel, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);


	ui_albumPrevBtn = lv_obj_create(ui_albumPage);
	lv_obj_set_width( ui_albumPrevBtn, 28);
	lv_obj_set_height( ui_albumPrevBtn, 25);
    lv_obj_align(ui_albumPrevBtn,LV_ALIGN_LEFT_MID,0,0);
	lv_obj_set_style_bg_opa(ui_albumPrevBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_albumPrevBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_bg_img_src( ui_albumPrevBtn, ui_imgset_iconPrev[0], LV_PART_MAIN | LV_STATE_DEFAULT );


	ui_albumNextBtn = lv_obj_create(ui_albumPage);
	lv_obj_set_width( ui_albumNextBtn, 28);
	lv_obj_set_height( ui_albumNextBtn, 25);
    lv_obj_align(ui_albumNextBtn,LV_ALIGN_RIGHT_MID,0,0);
	lv_obj_set_style_bg_opa(ui_albumNextBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_albumNextBtn, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_bg_img_src( ui_albumNextBtn, ui_imgset_iconNext[0], LV_PART_MAIN | LV_STATE_DEFAULT );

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

	#if 0// notic dialog
	ui_dialogPanel = lv_obj_create(ui_albumPage);
	lv_obj_set_width( ui_dialogPanel, 160);
	lv_obj_set_height( ui_dialogPanel, 120);
	lv_obj_set_align( ui_dialogPanel, LV_ALIGN_CENTER );
	// lv_obj_set_flex_flow(ui_dialogPanel,LV_FLEX_FLOW_COLUMN_WRAP);
	// lv_obj_set_flex_align(ui_dialogPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_clear_flag( ui_dialogPanel, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_bg_color(ui_dialogPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(ui_dialogPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_dialogPanel, 5, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_row(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_column(ui_dialogPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_add_flag( ui_dialogPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags
	lv_obj_set_style_text_font(ui_dialogPanel, &alifangyuan16, 0);


	lv_obj_t * ui_dialogTitle = lv_label_create(ui_dialogPanel);
	lv_obj_set_width( ui_dialogTitle, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogTitle, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogTitle, LV_ALIGN_TOP_LEFT );
	lv_obj_set_style_text_color(ui_dialogTitle, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_dialogTitle, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	//lv_obj_set_style_text_font(ui_dialogTitle, &lv_font_montserrat_16, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_text(ui_dialogTitle,"提醒:");

	ui_dialogContent = lv_label_create(ui_dialogPanel);
	lv_obj_set_width( ui_dialogContent, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_dialogContent, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_dialogContent, LV_ALIGN_CENTER );
	lv_obj_set_style_text_color(ui_dialogContent, lv_color_hex(0x808080), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_text_opa(ui_dialogContent, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_label_set_recolor(ui_dialogContent, 1);
	lv_label_set_text(ui_dialogContent,"SD卡 #ff0088 格式化成功#");

    // lv_obj_t *btn_cancel = lv_btn_create(ui_dialogPanel);
    // lv_obj_set_size(btn_cancel, 36, 26);  
	// lv_obj_set_align( btn_cancel, LV_ALIGN_BOTTOM_LEFT );

	// lv_obj_t *label_cancel = lv_label_create(btn_cancel);
    // lv_label_set_text(label_cancel, "取消");
	// lv_obj_set_align( label_cancel, LV_ALIGN_CENTER );

    // lv_obj_t *btn_confirm = lv_btn_create(ui_dialogPanel);
    // lv_obj_set_size(btn_confirm, 36, 26);  
	// lv_obj_set_align( btn_confirm, LV_ALIGN_BOTTOM_RIGHT );
	
    // lv_obj_t *label_confirm = lv_label_create(btn_confirm);
    // lv_label_set_text(label_confirm, "继续");
	// lv_obj_set_align( label_confirm, LV_ALIGN_CENTER );

	#endif

	ui_volPanel = lv_obj_create(ui_albumPage);	
	lv_obj_set_width( ui_volPanel, 160);
	lv_obj_set_height( ui_volPanel, 120);
	lv_obj_set_align( ui_volPanel, LV_ALIGN_CENTER );
	lv_obj_set_flex_flow(ui_volPanel,LV_FLEX_FLOW_COLUMN_WRAP);
	lv_obj_set_flex_align(ui_volPanel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	lv_obj_clear_flag( ui_volPanel, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_bg_color(ui_volPanel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(ui_volPanel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_row(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_column(ui_volPanel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_add_flag( ui_volPanel, LV_OBJ_FLAG_HIDDEN );   /// Flags

	#if 1
	ui_lisglabel = lv_label_create(ui_volPanel);
	lv_obj_set_style_text_font(ui_lisglabel, &lv_font_montserrat_28, 0);
	lv_obj_set_style_text_color(ui_lisglabel, lv_color_hex(0xFCA702), 0);
	lv_label_set_text(ui_lisglabel, LV_SYMBOL_VOLUME_MAX);
	#else
	lv_obj_t *ui_lisgImage = lv_img_create(ui_volPanel);
	lv_img_set_src(ui_lisgImage, &iconMenuVolume1);
	lv_obj_set_width( ui_lisgImage, LV_SIZE_CONTENT);  /// 1
	lv_obj_set_height( ui_lisgImage, LV_SIZE_CONTENT);   /// 1
	lv_obj_set_align( ui_lisgImage, LV_ALIGN_CENTER );
	lv_obj_add_flag( ui_lisgImage, LV_OBJ_FLAG_ADV_HITTEST );   /// Flags
	lv_obj_clear_flag( ui_lisgImage, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	#endif

	lv_obj_t * ui_list = lv_obj_create(ui_volPanel);
	lv_obj_set_width( ui_list, 180);
	lv_obj_set_height( ui_list, 40);
	lv_obj_set_align( ui_list, LV_ALIGN_CENTER );
	lv_obj_set_flex_flow(ui_list,LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(ui_list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_clear_flag( ui_list, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_radius(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_bg_color(ui_list, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(ui_list, 0, LV_PART_MAIN| LV_STATE_DEFAULT);

	for(uint8_t i=0;i<10;i++)
	{
		ui_volumeLevels[i]=lv_obj_create(ui_list);
		lv_obj_set_width( ui_volumeLevels[i], 6);
		lv_obj_set_height( ui_volumeLevels[i], 16);
		lv_obj_set_align( ui_volumeLevels[i], LV_ALIGN_CENTER );
		lv_obj_clear_flag( ui_volumeLevels[i], LV_OBJ_FLAG_SCROLLABLE );    /// Flags
		lv_obj_set_style_radius(ui_volumeLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);
		lv_obj_set_style_bg_color(ui_volumeLevels[i], lv_color_hex(0x6D6C6C), LV_PART_MAIN | LV_STATE_DEFAULT );
		lv_obj_set_style_bg_opa(ui_volumeLevels[i], 255, LV_PART_MAIN| LV_STATE_DEFAULT);
		lv_obj_set_style_border_width(ui_volumeLevels[i], 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	}

	
	if(camSetParam.volumeSet>10)
		camSetParam.volumeSet=10;

	render_vol_level(camSetParam.volumeSet);

	{
		extern void mute_speaker(uint8_t mute);
		mute_speaker(0);

	}

	album_9_Panel = lv_obj_create(ui_albumPage);	
	lv_obj_set_width( album_9_Panel, lv_obj_get_width(lv_scr_act()));
	lv_obj_set_height( album_9_Panel, lv_obj_get_height(lv_scr_act()));
	lv_obj_set_align( album_9_Panel, LV_ALIGN_CENTER );
	lv_obj_set_flex_flow(album_9_Panel,LV_FLEX_FLOW_ROW_WRAP);
	//lv_obj_set_flex_align(album_9_Panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_flex_align(album_9_Panel, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_SPACE_EVENLY);

	lv_obj_clear_flag( album_9_Panel, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	lv_obj_set_style_bg_color(album_9_Panel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	lv_obj_set_style_bg_opa(album_9_Panel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_border_width(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_left(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_right(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_top(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_bottom(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_row(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	lv_obj_set_style_pad_column(album_9_Panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);



	// lv_obj_set_flex_align(red_block, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_SPACE_EVENLY);

	// lv_obj_clear_flag( red_block, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
	// // lv_obj_set_style_bg_color(album_9_Panel, lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
	// // lv_obj_set_style_bg_opa(album_9_Panel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_border_width(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_left(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_right(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_top(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_bottom(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_row(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	// lv_obj_set_style_pad_column(red_block, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
	for(uint8_t i=0;i<9;i++)
	{

		albumDis[i].panel = lv_obj_create(album_9_Panel);
		#if LCD_VERTICAL && LCD_VIDEO_ROTATE_EN
		lv_obj_set_width( albumDis[i].panel,64 );//ALBUM_SUB_WIDTH
		lv_obj_set_height( albumDis[i].panel,96 );//ALBUM_SUB_HEIGHT
		#else
		lv_obj_set_width( albumDis[i].panel,ALBUM_SUB_WIDTH );//ALBUM_SUB_WIDTH
		lv_obj_set_height( albumDis[i].panel,ALBUM_SUB_HEIGHT );//ALBUM_SUB_HEIGHT
		#endif
		lv_obj_set_align( albumDis[i].panel, LV_ALIGN_CENTER );
		lv_obj_clear_flag( albumDis[i].panel, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
		lv_obj_set_style_border_color(albumDis[i].panel, lv_color_hex(0x0000FF), LV_PART_MAIN | LV_STATE_DEFAULT );
		//lv_obj_set_style_border_opa(albumDis[i].panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
		lv_obj_set_style_border_width(albumDis[i].panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
		lv_obj_set_style_bg_opa(albumDis[i].panel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
        // lv_obj_set_style_bg_color(albumDis[i].panel, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT );
		

		albumDis[i].img = lv_img_create(albumDis[i].panel);
		lv_obj_set_width( albumDis[i].img, LV_SIZE_CONTENT);  /// 1
		lv_obj_set_height( albumDis[i].img, LV_SIZE_CONTENT);   /// 1
		lv_obj_set_align( albumDis[i].img, LV_ALIGN_CENTER );
		// lv_obj_add_flag( albumDis[i].img, LV_OBJ_FLAG_HIDDEN );   /// Flags


		albumDis[i].dsc.data = NULL;
		albumDis[i].dsc.data_size = 2*ALBUM_SUB_WIDTH*ALBUM_SUB_HEIGHT;
		albumDis[i].dsc.header.w = ALBUM_SUB_WIDTH;
		albumDis[i].dsc.header.h = ALBUM_SUB_HEIGHT;
		albumDis[i].dsc.header.cf = LV_IMG_CF_TRUE_COLOR;


	    lv_img_set_src(albumDis[i].img, &(albumDis[i].dsc));

		#if LCD_VERTICAL && LCD_VIDEO_ROTATE_EN
		lv_obj_set_style_transform_pivot_x(albumDis[i].img,48,LV_PART_MAIN);
		lv_obj_set_style_transform_pivot_y(albumDis[i].img,32,LV_PART_MAIN);
		lv_obj_set_style_transform_angle(albumDis[i].img,2700,LV_PART_MAIN);
		
		#endif
	}
    

	album_state=0;
    printf("## lv_nesDis_cfg \n");
}





void lv_ablum_9_flush(void)
{
	static uint16 timer_count = 0;

	if((camera_gvar.page_cur == PAGE_ALBUM_9 ))//photo
	{
		if(timer_count%5)
		{
			if(ablum_flash_num)
			{
				printf("## lv_ablum_9_flush \n\r");
				for(uint8_t i=0;i<9;i++)
				{
					if(i<ablum_flash_num)
					{
						albumDis[i].dsc.data = (const uint8_t *)album_rgb_bufs[i];
						lv_img_set_src(albumDis[i].img, &(albumDis[i].dsc));
						lv_obj_clear_flag(albumDis[i].img, LV_OBJ_FLAG_HIDDEN );   /// Flags 
					}
					else
					{
						lv_obj_add_flag( albumDis[i].img, LV_OBJ_FLAG_HIDDEN );   /// Flags
						//albumDis[i].dsc.data = NULL;
					}
						
					// up sem 
				}
				ablum_flash_num =0;
			
			}
			if(Force_refresh){
				Force_refresh = 0;
				lv_obj_add_flag( albumDis[0].img, LV_OBJ_FLAG_HIDDEN ); 
			}
				
		}

		if(timer_count%2)
		{
	
			for(uint8_t i =0;i<9;i++)
			{
				if(album_focus ==i)
					lv_obj_set_style_border_width(albumDis[i].panel, 2, LV_PART_MAIN| LV_STATE_DEFAULT);
				else
					lv_obj_set_style_border_width(albumDis[i].panel, 0, LV_PART_MAIN| LV_STATE_DEFAULT);
			}
		}
		timer_count++;



	}
}

void load_latest_9_files(void)
{
	printf("load_latest_9_files albums_photo_count:%d album_state:%d\r\n",albums_photo_count,album_state);
	if((albums_photo_count==0)&&(album_state==0))
	{
		#if 1
		albums_photo_count = album_search_prev_9(search_results,album_cur_selected,1,9,0);
		printf("#####load_latest_9_files  albums_photo_count :%d\r\n",albums_photo_count);
		if(albums_photo_count)
		{
			#if 0
			prev_index_node = search_results[0]; // "上一组"的起始点
        	next_index_node = search_results[albums_photo_count - 1]; // "下一组"的起始点
			#else
			prev_index_node =search_results[albums_photo_count-1];
			next_index_node =search_results[0];
			#endif
			printf("## prev_index_node name :%s\n\r", prev_index_node->name); // 假设FileNode有name字段
			printf("## album_cur_selected name :%s\n\r", album_cur_selected->name); 
			printf("## next_index_node name :%s\n\r", next_index_node->name); 
			for (int i = 0; i < albums_photo_count; i++) {
				printf("## found_file%d :%s\n\r",i,search_results[i]->name); // 假设FileNode有name字段
			}
			album_focus =0;
		}
		#else
			albums_photo_count=9;
		#endif
	}
		
}

void update_array_after_delete(void){
	uint8_t Expected_pre_num;//删除后期望更新数组数据的个数 。eg ：删了index为1的照片 期望得到9-1=8张新的数据放入数组
	uint8_t delete_pre_num;//删除后实际得到的需要更新的图的数量
	uint8_t flush_array_start;
	//photo_9_flush_start == 0 时不需要手动更新数组 链表删除的时候 指针已经进行了更新
	if((albums_photo_count==0)&&(album_state==0) )
	{
		printf("## pre_index_node name :%s\n\r", prev_index_node->name); // 假设FileNode有name字段
		if (delete_photo_flag)
		{
			for (int i = 0; i < 9; i++) {
				printf("##delete before %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
			}
			Expected_pre_num = 9-photo_9_flush_start;
			if (photo_9_flush_start != 0){
				//删除后更新数组内容
				delete_pre_num = album_search_prev_9(search_results,next_index_node,1,9 ,0);
			}else{
				flush_array_start = photo_9_flush_start ;
			
				delete_pre_num = album_search_prev_9(search_results,album_cur_selected,1,Expected_pre_num,flush_array_start);
			}
			
			printf("## delete_pre_num  :%d  Expected_pre_num :%d  photo_9_flush_start :%d\n\r", delete_pre_num,Expected_pre_num,photo_9_flush_start); 
			if (delete_pre_num )
			{
				if (delete_pre_num == Expected_pre_num)//相等--》当前页面显示总数依旧可以保持9图
				{
					albums_photo_count = 9;
				}else{//不相等--》当前页面显示总数为now_show_photos_num -1;
					// if ((now_show_photos_num > 1)){ //删除之前 当前画面九宫格图片数量
						albums_photo_count = now_show_photos_num -1;
					// }
				}
				prev_index_node =search_results[albums_photo_count-1];
				next_index_node =search_results[0];
			}else{
				albums_photo_count = 0;
			}
				printf("## delete_pre_num  :%d  albums_photo_count :%d\n\r", delete_pre_num,albums_photo_count); 
			
			

			delete_photo_flag = 0;

			printf("albums_photo_count :%d\r\n",albums_photo_count);
			
							
				for (int i = 0; i < albums_photo_count; i++) {
				printf("##search_prev %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
				}
				album_focus =0;

			
		}
	}
}

//图片数据后缀数字越大，数据越新，显示为倒序显示，但是链表排序为正序
//所以显示的是下一个九张，实际上是获取链表往前数的九个数据
void next_show_9files(void)
{
	
			albums_photo_count = album_search_prev_9(search_results,prev_index_node,0,9,0);
		
			printf("albums_photo_count :%d\r\n",albums_photo_count);
			if(albums_photo_count)
			{
				// if (prev_index_node == album_list_head)//如果往前数到链表头 则没有下一页数据 
				// {
				// 	printf("## [next_show_9files]:this page reached the head of the linked list !!!! \n\r");
				// 	prev_index_node =album_list_head;
				// 	next_index_node =search_results[0];
				// }else{
					prev_index_node =search_results[albums_photo_count-1];
					next_index_node =search_results[0];
				// }
				
				
							
				for (int i = 0; i < albums_photo_count; i++) {
				printf("##search_prev %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
				}
				album_focus =0;

			}
		
	
}
//更新链表 在点击大图显示的上下切换使用 
uint8_t update_next_9_to_list(void){
	// if(albums_photo_count==0)
	// {
		printf("## pre_index_node name :%s\n\r", prev_index_node->name); // 假设FileNode有name字段

		albums_photo_count = album_search_prev_9(search_results,prev_index_node,0,9,0);
		if(albums_photo_count)
		{
				prev_index_node =search_results[albums_photo_count-1];
				next_index_node =search_results[0];
				
			for (int i = 0; i < albums_photo_count; i++) {
			printf("##search_prev %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
			}
			album_focus =0;
			return albums_photo_count;
		}
	// }
	// return 0;
}
extern uint8_t reverse_flag;
//更新链表 在点击大图显示的上下切换使用 
uint8_t update_prev_9_to_list(void){
	
			printf("## next_index_node name :%s\n\r", next_index_node->name); // 假设FileNode有name字段
#if 1
		reverse_flag = 1;
		albums_photo_count=album_search_next_9(search_results,next_index_node,0);
		reverse_flag = 0;
#endif
		//if(album_search_next_9(search_results,next_index_node,0))
		if(albums_photo_count)
		{
			prev_index_node =search_results[albums_photo_count-1];
			next_index_node =search_results[0];
		
		
			//albums_photo_count = album_search_prev_9(search_results,prev_index_node,0,9,0);

			for (int i = 0; i < albums_photo_count; i++) {
				printf("## search_next %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
			}
			album_focus =8;
		
			return albums_photo_count;
		}

}


void prev_show_9files(void)
{
	if((albums_photo_count==0)&&(album_state==0))
	{
		printf("## next_index_node name :%s\n\r", next_index_node->name); // 假设FileNode有name字段
#if 1
		reverse_flag = 1;
		albums_photo_count=album_search_next_9(search_results,next_index_node,0);
		reverse_flag = 0;
#endif
		//if(album_search_next_9(search_results,next_index_node,0))
		if(albums_photo_count)
		{
			prev_index_node =search_results[albums_photo_count-1];
			next_index_node =search_results[0];
		
		
			//albums_photo_count = album_search_prev_9(search_results,prev_index_node,0,9,0);

			for (int i = 0; i < albums_photo_count; i++) {
				printf("## search_next %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
			}
			album_focus =0;
		}
	}
}

void print_show_album_array(void) {
   
   for (int i = 0; i < albums_photo_count; i++) {
		printf("## search_next %d found_file:%s\n\r", i,search_results[i]->name); // 假设FileNode有name字段
	}
}
// void next_album_file_9_flash(void)
// {
// 	sprintf((char *)name_rec_photo,"%s%s","0:DCIM/",album_cur_selected->name);
// 	printf("name_rec_photo:%s func:%s LINE:%d\r\n",name_rec_photo,__FUNCTION__,__LINE__);
// 	album_file_small_preview(name_rec_photo,album_cur_selected->filetype); 
// 	//album_next_file();
// }

extern struct os_semaphore gui_sync_sem;

static void gui_pause_cb(void *param) {
    lv_timer_pause(lv_disp_get_default()->refr_timer);
	os_sema_up(&gui_sync_sem);// 通知暂停完成

}

static void gui_resume_cb(void *param) {
    lv_timer_resume(lv_disp_get_default()->refr_timer);
    lv_obj_t *img_obj = (lv_obj_t *)param;
    if(img_obj) lv_obj_invalidate(img_obj); // 触发重绘
    os_sema_up(&gui_sync_sem); // 通知恢复完成
}

void lvgl_pause_refresh(void) {
    lv_async_call(gui_pause_cb, NULL);       // 异步到 GUI 线程
    os_sema_down(&gui_sync_sem, osWaitForever); // 等暂停完成
}

void lvgl_resume_refresh(uint8_t img_indicate) {

    lv_async_call(gui_resume_cb, albumDis[img_indicate].img);   // 异步到 GUI 线程
    os_sema_down(&gui_sync_sem, osWaitForever); // 等恢复完成
}

/*******************************************************************************
 * 九宫格相册功能接口函数（为 ui_albumPage.c 提供接口）
 ******************************************************************************/

// 刷新九宫格显示
void ui_album_grid_refresh(void) {
	// TODO: 重新加载当前页的9张图片缩略图
	printf("【AlbumGrid】刷新九宫格显示，起始索引: %d\n", album_grid_start_index);

	// 刷新当前页的9个缩略图
	// 这里应该调用实际的刷新逻辑，暂时留空
}

// 显示大图预览
void ui_album_show_preview(uint8_t index) {
	// TODO: 显示指定索引的图片大图预览
	printf("【AlbumGrid】显示大图预览，索引: %d\n", index);

	// 切换到大图预览模式
	album_view_mode = 1;

	// 这里应该实现切换到大图预览的逻辑
	// 暂时留空
}

// 隐藏大图预览，返回九宫格模式
void ui_album_hide_preview(void) {
	// TODO: 隐藏大图预览，返回九宫格显示
	printf("【AlbumGrid】隐藏大图预览，返回九宫格\n");

	// 切换回九宫格模式
	album_view_mode = 0;

	// 这里应该实现返回九宫格模式的逻辑
	// 暂时留空
}

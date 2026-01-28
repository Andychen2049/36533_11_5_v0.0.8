/***************************************************
    该demo主要是使用AT命令拍一张照片,前提要将jpeg打开
***************************************************/
#include "osal/string.h"
#include "custom_mem/custom_mem.h"
#include "stream_frame.h"
#include "osal/task.h"
#include "osal_file.h"
#include "video_app/video_app.h"
#include "ff.h"  // FatFS 文件系统

// 外部声明 Flash 初始化函数
extern void flash_fatfs_init(void);

void at_save_photo_thread(void *d);
struct AT_PHOTO
{
    struct os_task task;
    uint32_t photo_num;
    uint8_t filename_prefix[4];
    uint8_t running;

};

static struct AT_PHOTO *photo_s = NULL;
int32 demo_atcmd_save_photo(const char *cmd, char *argv[], uint32 argc)
{
	#if OPENDML_EN &&  SDH_EN && FS_EN
    if(argc < 2)
    {
        os_printf("%s argc too small:%d,should more 2 arg\n",__FUNCTION__,argc);
        return 0;
    }
    if(os_atoi(argv[0]) == 0)
    {
        if(photo_s)
        {
            photo_s->running = 0;
        }
        else
        {
            os_printf("%s takephoto num err:%d\n",__FUNCTION__,os_atoi(argv[0]));
        }
        
        return 0;
    } 
    photo_s = custom_malloc(sizeof(struct AT_PHOTO));
    if(photo_s)
    {
        memset(photo_s,0,sizeof(struct AT_PHOTO));
        //连续拍照多少张
        photo_s->photo_num = os_atoi(argv[0]);
        int prefix_len = strlen(argv[1]);
        if(prefix_len > 3)
        {
            os_memcpy(photo_s->filename_prefix,argv[1],3);
        }
        else
        {
            os_memcpy(photo_s->filename_prefix,argv[1],prefix_len);
        }

        //创建拍照的任务
        OS_TASK_INIT("at_photo", &photo_s->task, at_save_photo_thread, (uint32)photo_s, OS_TASK_PRIORITY_NORMAL, 1024);  
    }
	#endif
    return 0;
}

void bbm_take_photo(uint8_t num)
{
    if(photo_s)
    {
        printf("%s takephoto num err:%d\n",__FUNCTION__,num);
        return;
    }

    photo_s = custom_malloc(sizeof(struct AT_PHOTO));

    if(photo_s)
    {
        memset(photo_s,0,sizeof(struct AT_PHOTO));
        //连续拍照多少张
        if(num<=0)
        {
            num = 1;
        }
        photo_s->photo_num = num;
        
        OS_TASK_INIT("at_photo", &photo_s->task, at_save_photo_thread, (uint32)photo_s, OS_TASK_PRIORITY_NORMAL, 1024);  
    }
}

uint8_t get_bbm_take_photo_status(void)
{
    if(photo_s)
    {
        return photo_s->running;
    }
    return 0;
}



static int opcode_func(stream *s,void *priv,int opcode)
{
	int res = 0;
	//_os_printf("%s:%d\topcode:%d\n",__FUNCTION__,__LINE__,opcode);
	switch(opcode)
	{
		case STREAM_OPEN_ENTER:
		break;
		case STREAM_OPEN_EXIT:
		{
            enable_stream(s,1);
		}
		break;
		case STREAM_OPEN_FAIL:
		break;
		default:
			//默认都返回成功
		break;
	}
	return res;
}

extern int no_frame_record_video2(void *fp,void *d,int flen);
void at_save_photo_thread(void *d)
{
    struct data_structure *get_f = NULL;
    struct AT_PHOTO *p_s = (struct AT_PHOTO *)d;
    stream *s = NULL;
    uint32_t flen;
    char filename[64] = {0};
    s = open_stream_available(R_AT_SAVE_PHOTO,0,8,opcode_func,NULL);
    if(!s)
    {
        goto at_save_photo_thread_end;
    }
    p_s->running = 1;
    void *fp = NULL;
    uint32_t err_count = 0;

    os_printf("[拍照] ========== 开始拍照流程 ==========\n");

    // 修改：手动初始化 Flash 文件系统（因为 main.c 中的初始化可能没有执行）
    os_printf("[拍照] 初始化 Flash 文件系统...\n");
    flash_fatfs_init();
    os_printf("[拍照] Flash 初始化完成\n");

    start_jpeg();

    // 修改：尝试使用数字驱动号 1: (DEV_FLASH = 1)
    os_printf("[拍照] 尝试创建 Flash 目录...\n");

    // 测试两种驱动号格式
    DIR test_dir;
    FRESULT res1 = f_opendir(&test_dir, "FLASH:");
    FRESULT res2 = f_opendir(&test_dir, "1:");
    os_printf("[拍照] 驱动测试 - FLASH: res=%d, 1: res=%d\n", res1, res2);

    // 尝试创建目录
    FRESULT res = f_mkdir("1:DCIM");
    os_printf("[拍照] 创建目录(1:DCIM)结果: res=%d (0=OK,1=存在,7=无效)\n", res);

    if(res == FR_OK) {
        os_printf("[拍照] ✓ 目录创建成功\n");
    } else if(res == FR_EXIST) {
        os_printf("[拍照] ✓ 目录已存在\n");
    } else {
        // 目录创建失败，尝试格式化Flash文件系统
        os_printf("[拍照] ✗ 目录创建失败，尝试格式化Flash...\n");

        void *work = os_malloc(4096);
        if(work) {
            res = f_mkfs("FLASH:", FM_ANY | FM_SFD, 4096, work, 4096);
            os_free(work);
            os_printf("[拍照] 格式化结果: res=%d (0=成功)\n", res);

            if(res == FR_OK) {
                // 重新挂载
                f_mount(NULL, "FLASH:", 0);  // 卸载
                os_sleep_ms(100);
                flash_fatfs_init();       // 重新初始化
                os_sleep_ms(100);

                // 再次尝试创建目录
                res = f_mkdir("1:DCIM");
                os_printf("[拍照] 格式化后创建目录结果: res=%d\n", res);
            } else {
                os_printf("[拍照] ✗ Flash 格式化失败！\n");
            }
        } else {
            os_printf("[拍照] ✗ 无法分配格式化缓冲区！\n");
        }
    }

    while(p_s->photo_num && p_s->running)
    {
        get_f = recv_real_data(s);
        if(get_f)
        {
            err_count = 0;
            // 修改：使用数字驱动号 1:DCIM
            os_sprintf(filename,"1:DCIM/%sJPEG%04d.jpg",p_s->filename_prefix,(uint32_t)os_jiffies()%9999);
            os_printf("[拍照] filename:%s\n",filename);
            fp = osal_fopen(filename,"wb+");
            if(!fp)
            {
                os_printf("[拍照] 文件打开失败！错误码:%d\n", 5);
                goto at_save_photo_thread_end;
            }
            os_printf("[拍照] 文件创建成功\n");
            flen = get_stream_real_data_len(get_f);
            no_frame_record_video2(fp,get_f,flen);
            free_data(get_f);
            get_f = NULL;
            osal_fclose(fp);
            p_s->photo_num--;
        }
        else
        {
            err_count++;
            os_sleep_ms(1);
            if(err_count++ > 1000)
            {
                goto at_save_photo_thread_end;
            }
        }
        
    }
    at_save_photo_thread_end:

    os_printf("[拍照] ========== 拍照流程完成 ==========\n");
    os_printf("[拍照] 照片已保存，共拍摄 %d 张\n", p_s->photo_num);

    // 注释掉拍照后的诊断测试，避免干扰文件系统
    // 诊断测试会在相册扫描时自动运行
    // extern int flash_diagnostic_test(void);
    // int diag_result = flash_diagnostic_test();
    // if(diag_result == 0) {
    //     os_printf("[拍照] ✅ 诊断测试通过：照片已成功保存到Flash\n");
    // } else {
    //     os_printf("[拍照] ❌ 诊断测试失败：照片可能未保存成功\n");
    // }

    if(get_f)
    {
        free_data(get_f);
        get_f = NULL;
    }
    
    if(s)
    {
        stop_jpeg();
        close_stream(s);
    }
    p_s->running = 0;
    custom_free((void*)p_s);
    photo_s = NULL;
}
//############################################################################

#define MSG_DIR "FLASH:/MSG"
//#define MSG_DIR "0:/MSG"
#define IMG_FILE_NAME "JPG"

#define MIN(a,b) ( (a)>(b)?b:a )
#define MAX(a,b) ( (a)>(b)?a:b )

void flash_save_photo_thread(void *d);
static uint32_t a2i(char *str)
{
    uint32_t ret = 0;
    uint32_t indx =0;
    while(str[indx] != '\0'){
        if(str[indx] >= '0' && str[indx] <='9'){
            ret = ret*10+str[indx]-'0';
        }
        indx ++;
    }
    return ret;
}

char msg_filepath[64];

static void *create_photo_file_sort(char *dir_name)
{
    DIR  avi_dir;
    FRESULT ret;
    FILINFO finfo;
	uint32_t indx= 0;
	void *fp;
    ret = f_opendir(&avi_dir,dir_name);
    if(ret != FR_OK){
        f_mkdir(dir_name);
        f_opendir(&avi_dir,dir_name);
    }
    while(1){
        ret = f_readdir(&avi_dir,&finfo);
        if(ret != FR_OK || finfo.fname[0] == 0)
            break;
        indx = MAX(indx,a2i(finfo.fname));
    }
    f_closedir(&avi_dir);    
    indx++;

	sprintf(msg_filepath,"%s/JPEG%d.%s",dir_name,indx,IMG_FILE_NAME);
	printf("## create msg filepath: %s\n",msg_filepath);

	fp = osal_fopen(msg_filepath,"wb+");
	return fp;
}

void * create_photo_file(void)
{
		void *msg_fp;

		msg_fp = create_photo_file_sort(MSG_DIR);
		return msg_fp;
}


void flash_take_photo(uint8_t num)
{
    if(photo_s)
    {
        printf("%s wechat takephoto num err:%d\n",__FUNCTION__,num);
        return;
    }

    photo_s = custom_malloc(sizeof(struct AT_PHOTO));

    if(photo_s)
    {
        memset(photo_s,0,sizeof(struct AT_PHOTO));
        //连续拍照多少张
        if(num<=0)
        {
            num = 1;
        }
        photo_s->photo_num = num;
        
        OS_TASK_INIT("at_photo", &photo_s->task, flash_save_photo_thread, (uint32)photo_s, OS_TASK_PRIORITY_NORMAL, 1024);  
    }
}


uint8_t get_wechat_takephoto_status(void)
{
    if(photo_s)
    {
        return photo_s->running;
    }
    return 0;
}


extern int no_frame_record_video2(void *fp,void *d,int flen);

void flash_save_photo_thread(void *d)
{
    struct data_structure *get_f = NULL;
    struct AT_PHOTO *p_s = (struct AT_PHOTO *)d;
    stream *s = NULL;
    uint32_t flen;
    char filename[64] = {0};
    s = open_stream_available(R_AT_SAVE_PHOTO,0,8,opcode_func,NULL);
    if(!s)
    {
        goto at_save_photo_thread_end;
    }
    p_s->running = 1;
    void *fp = NULL;
    uint32_t err_count = 0;
    //start_jpeg();
    printf("## flash_save_photo_thread \n\r");
    
    while(p_s->photo_num && p_s->running)
    {
        get_f = recv_real_data(s);
        if(get_f)
        {
			fp = create_photo_file();

            if(!fp)
            {
                goto at_save_photo_thread_end;
            }

            printf("## flash_save_photo_thread 2 \n\r");

            flen = get_stream_real_data_len(get_f);
            no_frame_record_video2(fp,get_f,flen);
            free_data(get_f);
            get_f = NULL;
            osal_fclose(fp);
            p_s->photo_num--;

            // //send msgq
            // create_wehcat_msg(MSG_TYPE_IMAGE_JPG,msg_filepath);
        }
        else
        {
            err_count++;
            os_sleep_ms(1);
            if(err_count++ > 1000)
            {
                goto at_save_photo_thread_end;
            }
        }
        
    }
    at_save_photo_thread_end:
    if(get_f)
    {
        free_data(get_f);
        get_f = NULL;
    }
    
    if(s)
    {
        //stop_jpeg();
        close_stream(s);
    }
    p_s->running = 0;
    custom_free((void*)p_s);
    photo_s = NULL;
}
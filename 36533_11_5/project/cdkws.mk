.PHONY: clean All Project_Title Project_PreBuild Project_Build Project_PostBuild

All: Project_Title Project_PreBuild Project_Build Project_PostBuild

Project_Title:
	@echo "----------Building project:[ fpv_app_umac4 - FLASH ]----------"

Project_PreBuild:
	@echo Executing Pre Build commands ...
	@export CDKPath="D:/C-Sky/CDK" CDK_VERSION="V2.24.14" CPU="CK803S" ProjectName="fpv_app_umac4" ProjectPath="E:/TAXIN_code/36533_11_5_v0.0.7/36533_11_5/project/" && E:/TAXIN_code/36533_11_5_v0.0.7/36533_11_5/project/prebuild.sh $<
	@echo Done

Project_Build:
	@make -r -f fpv_app_umac4.mk -j 16 -C  ./ 

Project_PostBuild:
	@echo Executing Post Build commands ...
	@export CDKPath="D:/C-Sky/CDK" CDK_VERSION="V2.24.14" CPU="CK803S" ProjectName="fpv_app_umac4" ProjectPath="E:/TAXIN_code/36533_11_5_v0.0.7/36533_11_5/project/" && E:/TAXIN_code/36533_11_5_v0.0.7/36533_11_5/project/BuildBIN.sh
	@echo Done


clean:
	@echo "----------Cleaning project:[ fpv_app_umac4 - FLASH ]----------"


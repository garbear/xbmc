set(SOURCES TestGUIControl.cpp
            TestGUIControlFactory.cpp
            TestGUIControlGroup.cpp
            TestGUIControlGroupMask.cpp
            TestGUIControlGroupMaskD3D.cpp
            TestGUIControlGroupMaskGLES.cpp
            TestGamesGUIInfo.cpp
            TestGUIFixedListContainer.cpp
            TestGUIFontManager.cpp
            TestGUIFontTTF.cpp
            TestGUIImage.cpp
            TestGUIPanelContainer.cpp
            TestGUILabel.cpp
            TestGUIListItemLayout.cpp
            TestGUITextLayout.cpp
            TestGUIWindowOnAction.cpp
            TestGUIWindowOnMessage.cpp
            TestSkinMapManager.cpp
            TestSmartHomeProperty.cpp
)

core_add_test_library(guilib_test)

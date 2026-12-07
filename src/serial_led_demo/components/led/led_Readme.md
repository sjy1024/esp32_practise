# 自己写的led组件
**文件夹结构**
```
└── components/                 ★ 新建：自定义组件的约定俗成位置
    └── led/
        ├── CMakeLists.txt      ← 新
        ├── include/
        │   └── led.h           ← 新：对外接口（"合同"）
        └── led.c               ← 新：实现（main 不需要知道细节）
```
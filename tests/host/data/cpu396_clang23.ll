; LOOM-8 up U12c: an extract of the open pi32v2 clang 23.1.6's DH+song unity.ll (toolchain = "llvm", cpu_clock = 396),
; for tests/host/cpu396_ir_check.py --self-test: every function the check reads, whole, and bootguard_s's type line
; (14 of 1930 functions; made by mk_clang23.py, private notes)

%struct.bootguard_s = type { i32, i32, i32 }

define internal void @fm1_fault(ptr noundef %0) #0 {
  %2 = alloca ptr, align 4
  %3 = alloca [12 x i8], align 1
  %4 = alloca i32, align 4
  %5 = alloca i32, align 4
  store ptr %0, ptr %2, align 4, !tbaa !26
  call void @llvm.lifetime.start.p0(ptr %3) #11
  call void @llvm.lifetime.start.p0(ptr %4) #11
  call void @fm1_audio_stop() #12
  call void @lcd_fill(i32 noundef 0, i32 noundef 0, i32 noundef 240, i32 noundef 240, i16 noundef zeroext -24576) #12
  call void @sys_box(i32 noundef 0, i32 noundef 8, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1489, i16 noundef zeroext -1, i32 noundef 1) #12
  %6 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  %7 = load ptr, ptr %2, align 4, !tbaa !26
  %8 = getelementptr inbounds nuw %struct.fm1_crash_t, ptr %7, i32 0, i32 2
  %9 = load i32, ptr %8, align 4, !tbaa !15
  call void @hexs(ptr noundef %6, i32 noundef %9) #12
  %10 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  call void @sys_box(i32 noundef 10, i32 noundef 40, i32 noundef 220, i32 noundef 0, ptr noundef %10, i16 noundef zeroext -1, i32 noundef 0) #12
  %11 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  %12 = load ptr, ptr %2, align 4, !tbaa !26
  %13 = getelementptr inbounds nuw %struct.fm1_crash_t, ptr %12, i32 0, i32 3
  %14 = load i32, ptr %13, align 4, !tbaa !16
  call void @hexs(ptr noundef %11, i32 noundef %14) #12
  %15 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  call void @sys_box(i32 noundef 10, i32 noundef 60, i32 noundef 220, i32 noundef 0, ptr noundef %15, i16 noundef zeroext -1, i32 noundef 0) #12
  %16 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  %17 = load ptr, ptr %2, align 4, !tbaa !26
  %18 = getelementptr inbounds nuw %struct.fm1_crash_t, ptr %17, i32 0, i32 5
  %19 = load i32, ptr %18, align 4, !tbaa !18
  call void @hexs(ptr noundef %16, i32 noundef %19) #12
  %20 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  call void @sys_box(i32 noundef 10, i32 noundef 84, i32 noundef 220, i32 noundef 0, ptr noundef %20, i16 noundef zeroext -1, i32 noundef 0) #12
  %21 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  %22 = load ptr, ptr %2, align 4, !tbaa !26
  %23 = getelementptr inbounds nuw %struct.fm1_crash_t, ptr %22, i32 0, i32 6
  %24 = load i32, ptr %23, align 4, !tbaa !19
  call void @hexs(ptr noundef %21, i32 noundef %24) #12
  %25 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  call void @sys_box(i32 noundef 10, i32 noundef 102, i32 noundef 220, i32 noundef 0, ptr noundef %25, i16 noundef zeroext -1, i32 noundef 0) #12
  %26 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  %27 = load ptr, ptr %2, align 4, !tbaa !26
  %28 = getelementptr inbounds nuw %struct.fm1_crash_t, ptr %27, i32 0, i32 4
  %29 = load i32, ptr %28, align 4, !tbaa !17
  call void @hexs(ptr noundef %26, i32 noundef %29) #12
  %30 = getelementptr inbounds [12 x i8], ptr %3, i32 0, i32 0
  call void @sys_box(i32 noundef 10, i32 noundef 120, i32 noundef 220, i32 noundef 0, ptr noundef %30, i16 noundef zeroext -1, i32 noundef 0) #12
  %31 = call i32 @fm1_ticks() #12
  store i32 %31, ptr %4, align 4, !tbaa !13
  br label %32

32:                                               ; preds = %37, %1
  %33 = call i32 @fm1_ticks() #12
  %34 = load i32, ptr %4, align 4, !tbaa !13
  %35 = sub i32 %33, %34
  %36 = icmp ult i32 %35, 96000000
  br i1 %36, label %37, label %38

37:                                               ; preds = %32
  br label %32, !llvm.loop !43

38:                                               ; preds = %32
  call void @llvm.lifetime.start.p0(ptr %5) #11
  %39 = call i32 @irq_save() #12
  store i32 %39, ptr %5, align 4, !tbaa !13
  call void @fm1_clock_restore() #12
  %40 = load i32, ptr %5, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %40) #12
  call void @llvm.lifetime.end.p0(ptr %5) #11
  call void @fm1_reboot() #12
  call void @llvm.lifetime.end.p0(ptr %4) #11
  call void @llvm.lifetime.end.p0(ptr %3) #11
  ret void
}

define dso_local void @shim_reboot() #0 {
  %1 = call i32 @irq_save() #12
  call void @fm1_clock_restore() #12
  call void @fm1_reboot() #12
  ret void
}

define internal void @fm1_clock_restore() #2 {
  %1 = load volatile i32, ptr inttoptr (i32 72108 to ptr), align 4, !tbaa !13
  %2 = and i32 %1, 4095
  %3 = icmp ne i32 %2, 268
  br i1 %3, label %4, label %9

4:                                                ; preds = %0
  %5 = load volatile i32, ptr inttoptr (i32 72104 to ptr), align 4, !tbaa !13
  %6 = and i32 %5, 3
  %7 = icmp eq i32 %6, 3
  br i1 %7, label %8, label %9

8:                                                ; preds = %4
  call void @fm1_clock_pll1(i32 noundef 270) #12
  br label %9

9:                                                ; preds = %8, %4, %0
  ret void
}

define dso_local i32 @plat_flash_id() #0 {
  %1 = load i32, ptr @fm1b_jedec, align 4, !tbaa !13
  ret i32 %1
}

define dso_local void @fm1_cstart() #0 {
  %1 = alloca ptr, align 4
  %2 = alloca ptr, align 4
  %3 = alloca i32, align 4
  %4 = alloca i32, align 4
  %5 = alloca i32, align 4
  %6 = alloca i32, align 4
  %7 = alloca ptr, align 4
  call void @llvm.lifetime.start.p0(ptr %1) #11
  call void @llvm.lifetime.start.p0(ptr %2) #11
  call void @llvm.lifetime.start.p0(ptr %3) #11
  call void @llvm.lifetime.start.p0(ptr %4) #11
  call void @llvm.lifetime.start.p0(ptr %5) #11
  call void @llvm.lifetime.start.p0(ptr %6) #11
  store i32 0, ptr %6, align 4, !tbaa !13
  call void @fm1_cpu1_stop() #12
  call void @fm1_time_init() #12
  call void @fm1_reset_reason() #12
  %8 = load i8, ptr @fm1_boot, align 4, !tbaa !1051
  %9 = zext i8 %8 to i32
  store i32 %9, ptr %3, align 4, !tbaa !13
  %10 = load i32, ptr %3, align 4, !tbaa !13
  %11 = and i32 %10, 4
  %12 = icmp ne i32 %11, 0
  br i1 %12, label %13, label %15

13:                                               ; preds = %0
  %14 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  store i32 %14, ptr @wdt_stage, align 4, !tbaa !13
  br label %15

15:                                               ; preds = %13, %0
  %16 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_boot, i32 4), align 4, !tbaa !1054
  store i32 %16, ptr %4, align 4, !tbaa !13
  %17 = load i8, ptr getelementptr inbounds nuw (i8, ptr @fm1_boot, i32 8), align 4, !tbaa !1055
  %18 = zext i8 %17 to i32
  store i32 %18, ptr %5, align 4, !tbaa !13
  call void @fm1_wdt_arm(i8 noundef zeroext 13) #12
  %19 = load i32, ptr @bootguard, align 4, !tbaa !1056
  %20 = icmp ne i32 %19, 1111970372
  br i1 %20, label %21, label %22

21:                                               ; preds = %15
  store i32 1111970372, ptr @bootguard, align 4, !tbaa !1056
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  br label %22

22:                                               ; preds = %21, %15
  %23 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  %24 = icmp ne i32 %23, 0
  br i1 %24, label %25, label %28

25:                                               ; preds = %22
  %26 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  %27 = add i32 %26, 1
  store i32 %27, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  br label %28

28:                                               ; preds = %25, %22
  store i32 1, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  %29 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  %30 = icmp uge i32 %29, 5
  br i1 %30, label %31, label %32

31:                                               ; preds = %28
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  call void @fm1_enter_uboot() #12
  br label %32

32:                                               ; preds = %31, %28
  %33 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  %34 = icmp uge i32 %33, 4
  br i1 %34, label %35, label %36

35:                                               ; preds = %32
  store i32 1, ptr %6, align 4, !tbaa !13
  br label %36

36:                                               ; preds = %35, %32
  %37 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  %38 = icmp uge i32 %37, 2
  %39 = zext i1 %38 to i32
  %40 = shl i32 %39, 8
  %41 = load i32, ptr %3, align 4, !tbaa !13
  %42 = or i32 %41, %40
  store i32 %42, ptr %3, align 4, !tbaa !13
  call void @fm1_irq_init() #12
  store ptr @_bss_start, ptr %2, align 4, !tbaa !7
  br label %43

43:                                               ; preds = %48, %36
  %44 = load ptr, ptr %2, align 4, !tbaa !7
  %45 = icmp ult ptr %44, @_bss_end
  br i1 %45, label %46, label %51

46:                                               ; preds = %43
  %47 = load ptr, ptr %2, align 4, !tbaa !7
  store i32 0, ptr %47, align 4, !tbaa !13
  br label %48

48:                                               ; preds = %46
  %49 = load ptr, ptr %2, align 4, !tbaa !7
  %50 = getelementptr inbounds nuw i32, ptr %49, i32 1
  store ptr %50, ptr %2, align 4, !tbaa !7
  br label %43, !llvm.loop !1060

51:                                               ; preds = %43
  %52 = load i32, ptr @_rt_load, align 4, !tbaa !13
  %53 = icmp eq i32 %52, 826363212
  br i1 %53, label %54, label %58

54:                                               ; preds = %51
  call void @llvm.lifetime.start.p0(ptr %7) #11
  %55 = call ptr @boot_image(ptr noundef @_rt_load, ptr noundef @_rt_start, ptr noundef @_rt_end) #12
  store ptr %55, ptr %7, align 4, !tbaa !7
  %56 = load ptr, ptr %7, align 4, !tbaa !7
  %57 = call ptr @boot_image(ptr noundef %56, ptr noundef @_data_start, ptr noundef @_data_end) #12
  call void @llvm.lifetime.end.p0(ptr %7) #11
  br label %85

58:                                               ; preds = %51
  store ptr @_data_load, ptr %1, align 4, !tbaa !7
  store ptr @_data_start, ptr %2, align 4, !tbaa !7
  br label %59

59:                                               ; preds = %66, %58
  %60 = load ptr, ptr %2, align 4, !tbaa !7
  %61 = icmp ult ptr %60, @_data_end
  br i1 %61, label %62, label %71

62:                                               ; preds = %59
  %63 = load ptr, ptr %1, align 4, !tbaa !7
  %64 = load i32, ptr %63, align 4, !tbaa !13
  %65 = load ptr, ptr %2, align 4, !tbaa !7
  store i32 %64, ptr %65, align 4, !tbaa !13
  br label %66

66:                                               ; preds = %62
  %67 = load ptr, ptr %1, align 4, !tbaa !7
  %68 = getelementptr inbounds nuw i32, ptr %67, i32 1
  store ptr %68, ptr %1, align 4, !tbaa !7
  %69 = load ptr, ptr %2, align 4, !tbaa !7
  %70 = getelementptr inbounds nuw i32, ptr %69, i32 1
  store ptr %70, ptr %2, align 4, !tbaa !7
  br label %59, !llvm.loop !1061

71:                                               ; preds = %59
  store ptr @_rt_load, ptr %1, align 4, !tbaa !7
  store ptr @_rt_start, ptr %2, align 4, !tbaa !7
  br label %72

72:                                               ; preds = %79, %71
  %73 = load ptr, ptr %2, align 4, !tbaa !7
  %74 = icmp ult ptr %73, @_rt_end
  br i1 %74, label %75, label %84

75:                                               ; preds = %72
  %76 = load ptr, ptr %1, align 4, !tbaa !7
  %77 = load i32, ptr %76, align 4, !tbaa !13
  %78 = load ptr, ptr %2, align 4, !tbaa !7
  store i32 %77, ptr %78, align 4, !tbaa !13
  br label %79

79:                                               ; preds = %75
  %80 = load ptr, ptr %1, align 4, !tbaa !7
  %81 = getelementptr inbounds nuw i32, ptr %80, i32 1
  store ptr %81, ptr %1, align 4, !tbaa !7
  %82 = load ptr, ptr %2, align 4, !tbaa !7
  %83 = getelementptr inbounds nuw i32, ptr %82, i32 1
  store ptr %83, ptr %2, align 4, !tbaa !7
  br label %72, !llvm.loop !1062

84:                                               ; preds = %72
  br label %85

85:                                               ; preds = %84, %54
  call void @fm1_clock_restore() #12
  %86 = load i32, ptr %6, align 4, !tbaa !13
  %87 = icmp ne i32 %86, 0
  br i1 %87, label %88, label %89

88:                                               ; preds = %85
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  call void @fm1_enter_uboot() #12
  br label %89

89:                                               ; preds = %88, %85
  store ptr @_pool_start, ptr %2, align 4, !tbaa !7
  br label %90

90:                                               ; preds = %95, %89
  %91 = load ptr, ptr %2, align 4, !tbaa !7
  %92 = icmp ult ptr %91, @_pool_end
  br i1 %92, label %93, label %98

93:                                               ; preds = %90
  %94 = load ptr, ptr %2, align 4, !tbaa !7
  store i32 0, ptr %94, align 4, !tbaa !13
  br label %95

95:                                               ; preds = %93
  %96 = load ptr, ptr %2, align 4, !tbaa !7
  %97 = getelementptr inbounds nuw i32, ptr %96, i32 1
  store ptr %97, ptr %2, align 4, !tbaa !7
  br label %90, !llvm.loop !1063

98:                                               ; preds = %90
  call void @fm1_mailbox_clear() #12
  call void @fm1_guard_enable(i32 noundef 15) #12
  %99 = load i32, ptr %3, align 4, !tbaa !13
  %100 = lshr i32 %99, 8
  %101 = trunc i32 %100 to i8
  store i8 %101, ptr @safe_mode, align 1, !tbaa !48
  %102 = load i32, ptr %3, align 4, !tbaa !13
  %103 = trunc i32 %102 to i8
  store i8 %103, ptr @fm1_boot, align 4, !tbaa !1051
  %104 = load i32, ptr %4, align 4, !tbaa !13
  store i32 %104, ptr getelementptr inbounds nuw (i8, ptr @fm1_boot, i32 4), align 4, !tbaa !1054
  %105 = load i32, ptr %5, align 4, !tbaa !13
  %106 = trunc i32 %105 to i8
  store i8 %106, ptr getelementptr inbounds nuw (i8, ptr @fm1_boot, i32 8), align 4, !tbaa !1055
  call void @fm1_main() #12
  br label %107

107:                                              ; preds = %107, %98
  br label %107
}

define internal void @fm1_enter_uboot() #0 {
  %1 = alloca i32, align 4
  call void @llvm.lifetime.start.p0(ptr %1) #11
  call void asm sideeffect "cli", ""() #11, !srcloc !1064
  call void @fm1_cpu1_stop() #12
  %2 = load volatile i32, ptr inttoptr (i32 32432704 to ptr), align 4, !tbaa !13
  %3 = and i32 %2, 1
  %4 = icmp ne i32 %3, 0
  br i1 %4, label %6, label %5

5:                                                ; preds = %0
  store volatile i32 231, ptr inttoptr (i32 32432704 to ptr), align 4, !tbaa !13
  br label %6

6:                                                ; preds = %5, %0
  store volatile i32 0, ptr inttoptr (i32 32432968 to ptr), align 4, !tbaa !13
  store i32 0, ptr %1, align 4, !tbaa !13
  br label %7

7:                                                ; preds = %16, %6
  %8 = load i32, ptr %1, align 4, !tbaa !13
  %9 = icmp ult i32 %8, 16
  br i1 %9, label %10, label %19

10:                                               ; preds = %7
  %11 = load i32, ptr %1, align 4, !tbaa !13
  %12 = getelementptr inbounds nuw [16 x i8], ptr @fm1_enter_uboot.k, i32 0, i32 %11
  %13 = load i8, ptr %12, align 1, !tbaa !48
  %14 = load i32, ptr %1, align 4, !tbaa !13
  %15 = getelementptr inbounds nuw i8, ptr inttoptr (i32 29883776 to ptr), i32 %14
  store volatile i8 %13, ptr %15, align 1, !tbaa !48
  br label %16

16:                                               ; preds = %10
  %17 = load i32, ptr %1, align 4, !tbaa !13
  %18 = add i32 %17, 1
  store i32 %18, ptr %1, align 4, !tbaa !13
  br label %7, !llvm.loop !1065

19:                                               ; preds = %7
  call void @fm1_p33_or(i32 noundef 160, i8 noundef zeroext 16) #12
  br label %20

20:                                               ; preds = %20, %19
  br label %20
}

define internal ptr @boot_image(ptr noundef %0, ptr noundef %1, ptr noundef %2) #3 {
  %4 = alloca ptr, align 4
  %5 = alloca ptr, align 4
  %6 = alloca ptr, align 4
  %7 = alloca i32, align 4
  %8 = alloca i32, align 4
  store ptr %0, ptr %4, align 4, !tbaa !7
  store ptr %1, ptr %5, align 4, !tbaa !7
  store ptr %2, ptr %6, align 4, !tbaa !7
  call void @llvm.lifetime.start.p0(ptr %7) #11
  %9 = load ptr, ptr %6, align 4, !tbaa !7
  %10 = ptrtoint ptr %9 to i32
  %11 = load ptr, ptr %5, align 4, !tbaa !7
  %12 = ptrtoint ptr %11 to i32
  %13 = sub i32 %10, %12
  store i32 %13, ptr %7, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr %8) #11
  %14 = load ptr, ptr %4, align 4, !tbaa !7
  %15 = getelementptr inbounds i32, ptr %14, i32 4
  %16 = ptrtoint ptr %15 to i32
  %17 = icmp ugt i32 %16, ptrtoint (ptr @_app_xip_end to i32)
  br i1 %17, label %34, label %18

18:                                               ; preds = %3
  %19 = load ptr, ptr %4, align 4, !tbaa !7
  %20 = getelementptr inbounds i32, ptr %19, i32 0
  %21 = load i32, ptr %20, align 4, !tbaa !13
  %22 = icmp ne i32 %21, 826363212
  br i1 %22, label %34, label %23

23:                                               ; preds = %18
  %24 = load ptr, ptr %4, align 4, !tbaa !7
  %25 = getelementptr inbounds i32, ptr %24, i32 2
  %26 = load i32, ptr %25, align 4, !tbaa !13
  %27 = load i32, ptr %7, align 4, !tbaa !13
  %28 = icmp ne i32 %26, %27
  br i1 %28, label %34, label %29

29:                                               ; preds = %23
  %30 = load ptr, ptr %4, align 4, !tbaa !7
  %31 = getelementptr inbounds i32, ptr %30, i32 3
  %32 = load i32, ptr %31, align 4, !tbaa !13
  %33 = icmp ne i32 %32, 0
  br i1 %33, label %34, label %35

34:                                               ; preds = %29, %23, %18, %3
  call void @boot_bad() #12
  br label %35

35:                                               ; preds = %34, %29
  %36 = load ptr, ptr %4, align 4, !tbaa !7
  %37 = getelementptr inbounds i32, ptr %36, i32 1
  %38 = load i32, ptr %37, align 4, !tbaa !13
  store i32 %38, ptr %8, align 4, !tbaa !13
  %39 = load i32, ptr %8, align 4, !tbaa !13
  %40 = load ptr, ptr %4, align 4, !tbaa !7
  %41 = getelementptr inbounds i32, ptr %40, i32 4
  %42 = ptrtoint ptr %41 to i32
  %43 = sub i32 ptrtoint (ptr @_app_xip_end to i32), %42
  %44 = icmp ugt i32 %39, %43
  br i1 %44, label %53, label %45

45:                                               ; preds = %35
  %46 = load ptr, ptr %5, align 4, !tbaa !7
  %47 = load i32, ptr %7, align 4, !tbaa !13
  %48 = load ptr, ptr %4, align 4, !tbaa !7
  %49 = getelementptr inbounds i32, ptr %48, i32 4
  %50 = load i32, ptr %8, align 4, !tbaa !13
  %51 = call i32 @boot_lzma(ptr noundef %46, i32 noundef %47, ptr noundef %49, i32 noundef %50, ptr noundef @_pool_start) #12
  %52 = icmp ne i32 %51, 0
  br i1 %52, label %54, label %53

53:                                               ; preds = %45, %35
  call void @boot_bad() #12
  br label %54

54:                                               ; preds = %53, %45
  %55 = load ptr, ptr %4, align 4, !tbaa !7
  %56 = getelementptr inbounds i32, ptr %55, i32 4
  %57 = load i32, ptr %8, align 4, !tbaa !13
  %58 = add i32 %57, 3
  %59 = udiv i32 %58, 4
  %60 = getelementptr inbounds nuw i32, ptr %56, i32 %59
  call void @llvm.lifetime.end.p0(ptr %8) #11
  call void @llvm.lifetime.end.p0(ptr %7) #11
  ret ptr %60
}

define internal void @fm1_main() #0 {
  %1 = alloca i32, align 4
  %2 = alloca i32, align 4
  %3 = alloca i32, align 4
  %4 = alloca i32, align 4
  %5 = alloca i32, align 4
  %6 = alloca i32, align 4
  %7 = alloca i32, align 4
  %8 = alloca [16 x i8], align 1
  %9 = alloca i32, align 4
  %10 = alloca i32, align 4
  %11 = alloca ptr, align 4
  %12 = alloca i32, align 4
  %13 = alloca i32, align 4
  %14 = alloca i32, align 4
  call void @llvm.lifetime.start.p0(ptr %1) #11
  store i32 8192, ptr %1, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr %2) #11
  store i32 0, ptr %2, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr %3) #11
  store i32 0, ptr %3, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr %4) #11
  call void @llvm.lifetime.start.p0(ptr %5) #11
  call void @llvm.lifetime.start.p0(ptr %6) #11
  %15 = call i32 @irq_save() #12
  store i32 %15, ptr %6, align 4, !tbaa !13
  %16 = call zeroext i8 @fm1_p33_read(i32 noundef 6) #12
  store i8 %16, ptr @rails_boot, align 1, !tbaa !48
  %17 = call zeroext i8 @fm1_p33_read(i32 noundef 9) #12
  store i8 %17, ptr getelementptr inbounds nuw (i8, ptr @rails_boot, i32 1), align 1, !tbaa !48
  store i8 1, ptr @rails_tries, align 1, !tbaa !48
  br label %18

18:                                               ; preds = %30, %0
  call void @fm1_vdc14_raise(i32 noundef 7) #12
  call void @fm1_sysvdd_raise(i32 noundef 15) #12
  %19 = call i32 @fm1_vdc14() #12
  %20 = icmp eq i32 %19, 7
  br i1 %20, label %21, label %24

21:                                               ; preds = %18
  %22 = call i32 @fm1_sysvdd() #12
  %23 = icmp eq i32 %22, 15
  br i1 %23, label %28, label %24

24:                                               ; preds = %21, %18
  %25 = load i8, ptr @rails_tries, align 1, !tbaa !48
  %26 = zext i8 %25 to i32
  %27 = icmp eq i32 %26, 3
  br i1 %27, label %28, label %29

28:                                               ; preds = %24, %21
  br label %33

29:                                               ; preds = %24
  br label %30

30:                                               ; preds = %29
  %31 = load i8, ptr @rails_tries, align 1, !tbaa !48
  %32 = add i8 %31, 1
  store i8 %32, ptr @rails_tries, align 1, !tbaa !48
  br label %18

33:                                               ; preds = %28
  %34 = call zeroext i8 @fm1_p33_read(i32 noundef 0) #12
  store i8 %34, ptr @power_boot, align 1, !tbaa !48
  %35 = call zeroext i8 @fm1_p33_read(i32 noundef 5) #12
  store i8 %35, ptr getelementptr inbounds nuw (i8, ptr @power_boot, i32 1), align 1, !tbaa !48
  %36 = call zeroext i8 @fm1_p33_read(i32 noundef 7) #12
  store i8 %36, ptr getelementptr inbounds nuw (i8, ptr @power_boot, i32 2), align 1, !tbaa !48
  %37 = call zeroext i8 @fm1_p33_read(i32 noundef 116) #12
  store i8 %37, ptr getelementptr inbounds nuw (i8, ptr @power_boot, i32 3), align 1, !tbaa !48
  %38 = call i32 @fm1_power_stock() #12
  %39 = trunc i32 %38 to i8
  store i8 %39, ptr @power_fix, align 1, !tbaa !48
  call void @fm1_clock_read(ptr noundef @clock_boot) #12
  %40 = call i32 @fm1_clock_stock() #12
  %41 = trunc i32 %40 to i8
  store i8 %41, ptr @clock_fix, align 1, !tbaa !48
  %42 = call ptr @fl_far(ptr noundef @fl_jedec_ram) #12
  %43 = call i32 %42() #12
  store i32 %43, ptr @fm1b_jedec, align 4, !tbaa !13
  %44 = load i32, ptr @fm1b_jedec, align 4, !tbaa !13
  %45 = icmp eq i32 %44, 8740884
  br i1 %45, label %49, label %46

46:                                               ; preds = %33
  %47 = load i32, ptr @fm1b_jedec, align 4, !tbaa !13
  %48 = icmp eq i32 %47, 11755540
  br label %49

49:                                               ; preds = %46, %33
  %50 = phi i1 [ true, %33 ], [ %48, %46 ]
  %51 = zext i1 %50 to i32
  %52 = trunc i32 %51 to i8
  store i8 %52, ptr @flash_ok, align 1, !tbaa !48
  %53 = load i8, ptr @flash_ok, align 1, !tbaa !48
  %54 = icmp ne i8 %53, 0
  br i1 %54, label %55, label %58

55:                                               ; preds = %49
  %56 = call ptr @fl_far(ptr noundef @fl_uid_ram) #12
  %57 = call i32 %56(ptr noundef @flash_uid) #12
  br label %58

58:                                               ; preds = %55, %49
  %59 = load i32, ptr %6, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %59) #12
  %60 = load i8, ptr @flash_ok, align 1, !tbaa !48
  %61 = icmp ne i8 %60, 0
  br i1 %61, label %62, label %67

62:                                               ; preds = %58
  %63 = call i32 @rs_boot() #12
  %64 = call i32 @st_pool_boot() #12
  %65 = call i32 @ota_boot_cleanup() #12
  %66 = call i32 @fl_plain_window_init() #12
  call void @res_check() #12
  br label %67

67:                                               ; preds = %62, %58
  call void @llvm.lifetime.end.p0(ptr %6) #11
  call void @lcd_init() #12
  call void @palette_set(i32 noundef 1) #12
  call void @splash() #12
  %68 = load i32, ptr @fm1b_dbg, align 4, !tbaa !1069
  %69 = icmp ne i32 %68, 1145194289
  br i1 %69, label %70, label %72

70:                                               ; preds = %67
  %71 = call ptr @memset(ptr noundef @fm1b_dbg, i32 noundef 0, i32 noundef 52) #12
  store i32 1145194289, ptr @fm1b_dbg, align 4, !tbaa !1069
  br label %72

72:                                               ; preds = %70, %67
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 16), align 4, !tbaa !1007
  %73 = load i8, ptr @safe_mode, align 1, !tbaa !48
  %74 = icmp ne i8 %73, 0
  br i1 %74, label %75, label %76

75:                                               ; preds = %72
  call void @safe_main() #12
  br label %76

76:                                               ; preds = %75, %72
  %77 = load i32, ptr @fm1b_jedec, align 4, !tbaa !13
  %78 = icmp eq i32 %77, 8740884
  br i1 %78, label %79, label %82

79:                                               ; preds = %76
  call void @llvm.lifetime.start.p0(ptr %7) #11
  %80 = call i32 @irq_save() #12
  store i32 %80, ptr %7, align 4, !tbaa !13
  call void @fm1_clock_pll1(i32 noundef 297) #12
  %81 = load i32, ptr %7, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %81) #12
  call void @llvm.lifetime.end.p0(ptr %7) #11
  br label %82

82:                                               ; preds = %79, %76
  %83 = load i32, ptr @fm1_crash, align 4, !tbaa !10
  %84 = icmp eq i32 %83, 1129468744
  br i1 %84, label %85, label %99

85:                                               ; preds = %82
  %86 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 4), align 4, !tbaa !12
  %87 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 48), align 4, !tbaa !1070
  %88 = icmp ne i32 %86, %87
  br i1 %88, label %89, label %99

89:                                               ; preds = %85
  call void @llvm.lifetime.start.p0(ptr %8) #11
  %90 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 4), align 4, !tbaa !12
  store i32 %90, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 48), align 4, !tbaa !1070
  %91 = getelementptr inbounds [16 x i8], ptr %8, i32 0, i32 0
  store i8 80, ptr %91, align 1, !tbaa !48
  %92 = getelementptr inbounds [16 x i8], ptr %8, i32 0, i32 1
  store i8 67, ptr %92, align 1, !tbaa !48
  %93 = getelementptr inbounds [16 x i8], ptr %8, i32 0, i32 2
  store i8 32, ptr %93, align 1, !tbaa !48
  %94 = getelementptr inbounds [16 x i8], ptr %8, i32 0, i32 0
  %95 = getelementptr inbounds i8, ptr %94, i32 3
  %96 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 12), align 4, !tbaa !16
  call void @hexs(ptr noundef %95, i32 noundef %96) #12
  call void @sys_box(i32 noundef 0, i32 noundef 176, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1490, i16 noundef zeroext -1401, i32 noundef 1) #12
  %97 = getelementptr inbounds [16 x i8], ptr %8, i32 0, i32 0
  %98 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 4), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 196, i32 noundef 240, i32 noundef 0, ptr noundef %97, i16 noundef zeroext %98, i32 noundef 1) #12
  call void @fm1_wdt_feed() #12
  call void @fm1_delay_ms(i32 noundef 2500) #12
  call void @fm1_wdt_feed() #12
  call void @llvm.lifetime.end.p0(ptr %8) #11
  br label %99

99:                                               ; preds = %89, %85, %82
  %100 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 40), align 4, !tbaa !1071
  %101 = add i32 %100, 1
  store i32 %101, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 40), align 4, !tbaa !1071
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 8), align 4, !tbaa !1014
  call void @fm1_input_init() #12
  call void @fm1_adc_init() #12
  call void @panel_init() #12
  call void @led_pos_init() #12
  call void @cpu2_boot() #12
  store i8 1, ptr @cpu2_booting, align 1, !tbaa !48
  call void @app_init() #12
  store i8 0, ptr @cpu2_booting, align 1, !tbaa !48
  call void @audio_init() #12
  call void @usb_start() #12
  call void @uart_midi_init() #12
  call void @fm1_timer5_start(ptr noundef @isr_timer5, i32 noundef 4) #12
  call void @fm1_guard_lock_top() #12
  call void @fm1_irq_enable_all() #12
  call void @fm1_delay_ms(i32 noundef 30) #12
  %102 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_in, i32 4), align 4, !tbaa !374
  %103 = and i32 %102, 3
  %104 = icmp eq i32 %103, 3
  br i1 %104, label %105, label %106

105:                                              ; preds = %99
  call void @panel_setup() #12
  br label %106

106:                                              ; preds = %105, %99
  %107 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_in, i32 4), align 4, !tbaa !374
  %108 = load i8, ptr getelementptr inbounds nuw (i8, ptr @panel, i32 15), align 1, !tbaa !48
  %109 = zext i8 %108 to i32
  %110 = shl i32 1, %109
  %111 = and i32 %107, %110
  %112 = icmp ne i32 %111, 0
  br i1 %112, label %113, label %114

113:                                              ; preds = %106
  call void @enter_uboot(ptr noundef @.str.1491) #12
  br label %114

114:                                              ; preds = %113, %106
  call void @fm1_delay_ms(i32 noundef 400) #12
  call void @radio_boot_note() #12
  %115 = load i8, ptr @radio_last_bad, align 1, !tbaa !48
  %116 = icmp ne i8 %115, 0
  br i1 %116, label %118, label %117

117:                                              ; preds = %114
  call void @ble_start() #12
  br label %118

118:                                              ; preds = %117, %114
  call void @app_ui_init() #12
  br label %119

119:                                              ; preds = %270, %118
  call void @fm1_wdt_feed() #12
  %120 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  call void @usb_retry(i32 noundef %120) #12
  %121 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %122 = icmp ugt i32 %121, 30000
  br i1 %122, label %123, label %127

123:                                              ; preds = %119
  %124 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  %125 = icmp ne i32 %124, 0
  br i1 %125, label %126, label %127

126:                                              ; preds = %123
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  br label %127

127:                                              ; preds = %126, %123, %119
  call void @llvm.lifetime.start.p0(ptr %9) #11
  %128 = load volatile i16, ptr @fm1_an, align 2, !tbaa !423
  %129 = zext i16 %128 to i32
  %130 = icmp ne i32 %129, 0
  br i1 %130, label %135, label %131

131:                                              ; preds = %127
  %132 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @fm1_an, i32 4), align 2, !tbaa !1021
  %133 = zext i8 %132 to i32
  %134 = icmp ne i32 %133, 0
  br i1 %134, label %135, label %138

135:                                              ; preds = %131, %127
  %136 = load volatile i16, ptr getelementptr inbounds nuw (i8, ptr @fm1_an, i32 10), align 2, !tbaa !425
  %137 = zext i16 %136 to i32
  br label %140

138:                                              ; preds = %131
  %139 = call i32 @fm1_adc_read(i32 noundef 4) #12
  br label %140

140:                                              ; preds = %138, %135
  %141 = phi i32 [ %137, %135 ], [ %139, %138 ]
  store i32 %141, ptr %9, align 4, !tbaa !13
  %142 = load i32, ptr %9, align 4, !tbaa !13
  %143 = icmp sge i32 %142, 0
  br i1 %143, label %144, label %162

144:                                              ; preds = %140
  %145 = load i32, ptr %9, align 4, !tbaa !13
  %146 = mul nsw i32 %145, 16
  %147 = load i32, ptr %1, align 4, !tbaa !13
  %148 = sub nsw i32 %146, %147
  %149 = sdiv i32 %148, 8
  %150 = load i32, ptr %1, align 4, !tbaa !13
  %151 = add nsw i32 %150, %149
  store i32 %151, ptr %1, align 4, !tbaa !13
  %152 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @remote, i32 36), align 4, !tbaa !1072
  %153 = icmp sge i32 %152, 0
  br i1 %153, label %154, label %156

154:                                              ; preds = %144
  %155 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @remote, i32 36), align 4, !tbaa !1072
  br label %159

156:                                              ; preds = %144
  %157 = load i32, ptr %1, align 4, !tbaa !13
  %158 = sdiv i32 %157, 4
  br label %159

159:                                              ; preds = %156, %154
  %160 = phi i32 [ %155, %154 ], [ %158, %156 ]
  %161 = call i32 @mirror_in_master(i32 noundef %160) #12
  store volatile i32 %161, ptr @master_pos, align 4, !tbaa !13
  br label %162

162:                                              ; preds = %159, %140
  call void @llvm.lifetime.end.p0(ptr %9) #11
  %163 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %164 = load i32, ptr %2, align 4, !tbaa !13
  %165 = sub i32 %163, %164
  %166 = icmp uge i32 %165, 100
  br i1 %166, label %167, label %200

167:                                              ; preds = %162
  call void @llvm.lifetime.start.p0(ptr %10) #11
  %168 = load volatile i16, ptr @fm1_an, align 2, !tbaa !423
  %169 = zext i16 %168 to i32
  %170 = icmp ne i32 %169, 0
  br i1 %170, label %175, label %171

171:                                              ; preds = %167
  %172 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @fm1_an, i32 4), align 2, !tbaa !1021
  %173 = zext i8 %172 to i32
  %174 = icmp ne i32 %173, 0
  br i1 %174, label %175, label %178

175:                                              ; preds = %171, %167
  %176 = load volatile i16, ptr getelementptr inbounds nuw (i8, ptr @fm1_an, i32 12), align 2, !tbaa !1073
  %177 = zext i16 %176 to i32
  br label %180

178:                                              ; preds = %171
  %179 = call i32 @fm1_adc_read(i32 noundef 3) #12
  br label %180

180:                                              ; preds = %178, %175
  %181 = phi i32 [ %177, %175 ], [ %179, %178 ]
  store i32 %181, ptr %10, align 4, !tbaa !13
  %182 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  store i32 %182, ptr %2, align 4, !tbaa !13
  %183 = load i32, ptr %10, align 4, !tbaa !13
  %184 = icmp sgt i32 %183, 0
  br i1 %184, label %185, label %199

185:                                              ; preds = %180
  %186 = load i32, ptr @batt_raw, align 4, !tbaa !13
  %187 = icmp ne i32 %186, 0
  br i1 %187, label %188, label %195

188:                                              ; preds = %185
  %189 = load i32, ptr @batt_raw, align 4, !tbaa !13
  %190 = load i32, ptr %10, align 4, !tbaa !13
  %191 = load i32, ptr @batt_raw, align 4, !tbaa !13
  %192 = sub nsw i32 %190, %191
  %193 = sdiv i32 %192, 16
  %194 = add nsw i32 %189, %193
  br label %197

195:                                              ; preds = %185
  %196 = load i32, ptr %10, align 4, !tbaa !13
  br label %197

197:                                              ; preds = %195, %188
  %198 = phi i32 [ %194, %188 ], [ %196, %195 ]
  store i32 %198, ptr @batt_raw, align 4, !tbaa !13
  br label %199

199:                                              ; preds = %197, %180
  call void @llvm.lifetime.end.p0(ptr %10) #11
  br label %200

200:                                              ; preds = %199, %162
  store i32 2, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  call void @ble_poll() #12
  store i32 3, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  call void @llvm.lifetime.start.p0(ptr %11) #11
  call void @llvm.lifetime.start.p0(ptr %12) #11
  store i32 0, ptr %4, align 4, !tbaa !13
  %201 = call i32 @ota_frame_get(ptr noundef %11, ptr noundef %12) #12
  store i32 %201, ptr %5, align 4, !tbaa !13
  %202 = load i32, ptr %5, align 4, !tbaa !13
  %203 = icmp ne i32 %202, 0
  br i1 %203, label %204, label %231

204:                                              ; preds = %200
  %205 = load ptr, ptr %11, align 4, !tbaa !50
  %206 = load i32, ptr %12, align 4, !tbaa !13
  %207 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %208 = call i32 @ann_frame(ptr noundef %205, i32 noundef %206, i32 noundef %207) #12
  %209 = icmp ne i32 %208, 0
  br i1 %209, label %230, label %210

210:                                              ; preds = %204
  %211 = load ptr, ptr %11, align 4, !tbaa !50
  %212 = load i32, ptr %12, align 4, !tbaa !13
  %213 = call i32 @log_frame(ptr noundef %211, i32 noundef %212) #12
  %214 = icmp ne i32 %213, 0
  br i1 %214, label %230, label %215

215:                                              ; preds = %210
  %216 = load ptr, ptr %11, align 4, !tbaa !50
  %217 = load i32, ptr %12, align 4, !tbaa !13
  %218 = call i32 @remote_frame(ptr noundef %216, i32 noundef %217) #12
  %219 = icmp ne i32 %218, 0
  br i1 %219, label %230, label %220

220:                                              ; preds = %215
  %221 = load ptr, ptr %11, align 4, !tbaa !50
  %222 = load i32, ptr %12, align 4, !tbaa !13
  %223 = call i32 @bta_frame(ptr noundef %221, i32 noundef %222) #12
  %224 = icmp ne i32 %223, 0
  br i1 %224, label %230, label %225

225:                                              ; preds = %220
  %226 = load ptr, ptr %11, align 4, !tbaa !50
  %227 = load i32, ptr %12, align 4, !tbaa !13
  %228 = call i32 @app_sysex(ptr noundef %226, i32 noundef %227) #12
  %229 = icmp ne i32 %228, 0
  br i1 %229, label %230, label %231

230:                                              ; preds = %225, %220, %215, %210, %204
  call void @ota_frame_done() #12
  store i32 1, ptr %4, align 4, !tbaa !13
  br label %231

231:                                              ; preds = %230, %225, %200
  call void @llvm.lifetime.end.p0(ptr %12) #11
  call void @llvm.lifetime.end.p0(ptr %11) #11
  store i32 4, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  %232 = load i32, ptr %5, align 4, !tbaa !13
  %233 = icmp ne i32 %232, 0
  br i1 %233, label %234, label %239

234:                                              ; preds = %231
  %235 = load i32, ptr %4, align 4, !tbaa !13
  %236 = icmp ne i32 %235, 0
  br i1 %236, label %239, label %237

237:                                              ; preds = %234
  %238 = call i32 @ota_service() #12
  call void @usb_cmd(i32 noundef %238) #12
  br label %239

239:                                              ; preds = %237, %234, %231
  call void @bu_step() #12
  %240 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 94), align 2, !tbaa !1074
  %241 = icmp ne i8 %240, 0
  br i1 %241, label %242, label %256

242:                                              ; preds = %239
  store volatile i8 0, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 94), align 2, !tbaa !1074
  call void @app_panic() #12
  call void @llvm.lifetime.start.p0(ptr %13) #11
  %243 = call i32 @irq_save() #12
  store i32 %243, ptr %13, align 4, !tbaa !13
  call void @fm1_clock_restore() #12
  %244 = load i32, ptr %13, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %244) #12
  call void @llvm.lifetime.end.p0(ptr %13) #11
  %245 = load i8, ptr @flash_ok, align 1, !tbaa !48
  %246 = icmp ne i8 %245, 0
  br i1 %246, label %247, label %249

247:                                              ; preds = %242
  %248 = call i32 @ota_session() #12
  br label %249

249:                                              ; preds = %247, %242
  %250 = load i32, ptr @fm1b_jedec, align 4, !tbaa !13
  %251 = icmp eq i32 %250, 8740884
  br i1 %251, label %252, label %255

252:                                              ; preds = %249
  call void @llvm.lifetime.start.p0(ptr %14) #11
  %253 = call i32 @irq_save() #12
  store i32 %253, ptr %14, align 4, !tbaa !13
  call void @fm1_clock_pll1(i32 noundef 297) #12
  %254 = load i32, ptr %14, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %254) #12
  call void @llvm.lifetime.end.p0(ptr %14) #11
  br label %255

255:                                              ; preds = %252, %249
  call void @app_ui_init() #12
  br label %256

256:                                              ; preds = %255, %239
  %257 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 93), align 1, !tbaa !1075
  %258 = icmp ne i8 %257, 0
  br i1 %258, label %259, label %260

259:                                              ; preds = %256
  call void @enter_uboot(ptr noundef @.str.1492) #12
  br label %260

260:                                              ; preds = %259, %256
  %261 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %262 = load i32, ptr %3, align 4, !tbaa !13
  %263 = sub i32 %261, %262
  %264 = icmp uge i32 %263, 16
  br i1 %264, label %265, label %269

265:                                              ; preds = %260
  %266 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  store i32 %266, ptr %3, align 4, !tbaa !13
  %267 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 28), align 4, !tbaa !1076
  %268 = add i32 %267, 1
  store i32 %268, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 28), align 4, !tbaa !1076
  store i32 5, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  call void @app_frame() #12
  br label %270

269:                                              ; preds = %260
  store i32 6, ptr getelementptr inbounds nuw (i8, ptr @fm1b_dbg, i32 44), align 4, !tbaa !1053
  call void @app_input_only() #12
  br label %270

270:                                              ; preds = %269, %265
  br label %119
}

define internal void @fm1_clock_pll1(i32 noundef %0) #2 {
  %2 = alloca i32, align 4
  store i32 %0, ptr %2, align 4, !tbaa !13
  %3 = call ptr @fl_far(ptr noundef @fm1_clock_pll1_ram) #12
  %4 = load i32, ptr %2, align 4, !tbaa !13
  call void %3(i32 noundef %4) #12
  ret void
}

define internal void @fm1_cpu1_failure(i32 noundef %0, i32 noundef %1, i32 noundef %2) #8 {
  %4 = alloca i32, align 4
  %5 = alloca i32, align 4
  %6 = alloca i32, align 4
  %7 = alloca i32, align 4
  store i32 %0, ptr %4, align 4, !tbaa !13
  store i32 %1, ptr %5, align 4, !tbaa !13
  store i32 %2, ptr %6, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr %7) #11
  %8 = load i32, ptr @fm1_crash, align 4, !tbaa !10
  %9 = icmp eq i32 %8, 1129468744
  br i1 %9, label %10, label %12

10:                                               ; preds = %3
  %11 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 4), align 4, !tbaa !12
  br label %13

12:                                               ; preds = %3
  br label %13

13:                                               ; preds = %12, %10
  %14 = phi i32 [ %11, %10 ], [ 0, %12 ]
  store i32 %14, ptr %7, align 4, !tbaa !13
  call void asm sideeffect "cli", "~{memory}"() #11, !srcloc !1499
  call void @fm1_cpu1_stop() #12
  store i32 1129468744, ptr @fm1_crash, align 4, !tbaa !10
  %15 = load i32, ptr %7, align 4, !tbaa !13
  %16 = add i32 %15, 1
  store i32 %16, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 4), align 4, !tbaa !12
  %17 = load i32, ptr %4, align 4, !tbaa !13
  %18 = add i32 256, %17
  store i32 %18, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 8), align 4, !tbaa !15
  %19 = load i32, ptr %5, align 4, !tbaa !13
  store i32 %19, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 12), align 4, !tbaa !16
  %20 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_cpu1_fault, i32 24), align 4, !tbaa !40
  store i32 %20, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 16), align 4, !tbaa !17
  %21 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_cpu1_fault, i32 16), align 4, !tbaa !38
  store i32 %21, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 20), align 4, !tbaa !18
  %22 = load i32, ptr %6, align 4, !tbaa !13
  store i32 %22, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 24), align 4, !tbaa !19
  %23 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_cpu1_mb, i32 40), align 8, !tbaa !462
  store i32 %23, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 28), align 4, !tbaa !20
  %24 = call i32 @fm1_uptime_ms() #12
  store i32 %24, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 40), align 4, !tbaa !23
  call void @fm1_reboot() #12
  br label %25

25:                                               ; preds = %25, %13
  br label %25
}

define internal void @boot_bad() #0 {
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  call void @fm1_enter_uboot() #12
  ret void
}

define internal void @safe_main() #0 {
  %1 = alloca [24 x i8], align 1
  %2 = alloca i32, align 4
  %3 = alloca i32, align 4
  %4 = alloca i32, align 4
  %5 = alloca i32, align 4
  %6 = alloca ptr, align 4
  %7 = alloca i32, align 4
  call void @llvm.lifetime.start.p0(ptr %1) #11
  call void @llvm.lifetime.start.p0(ptr %2) #11
  call void @llvm.lifetime.start.p0(ptr %3) #11
  call void @llvm.lifetime.start.p0(ptr %4) #11
  call void @lcd_fill(i32 noundef 0, i32 noundef 0, i32 noundef 240, i32 noundef 240, i16 noundef zeroext 0) #12
  %8 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 8), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 18, i32 noundef 240, i32 noundef 1, ptr noundef @.str.1499, i16 noundef zeroext %8, i32 noundef 1) #12
  call void @sys_box(i32 noundef 0, i32 noundef 52, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1500, i16 noundef zeroext -1, i32 noundef 1) #12
  call void @sys_box(i32 noundef 0, i32 noundef 72, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1501, i16 noundef zeroext -1, i32 noundef 1) #12
  call void @sys_box(i32 noundef 0, i32 noundef 102, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1502, i16 noundef zeroext -1, i32 noundef 1) #12
  call void @sys_box(i32 noundef 0, i32 noundef 122, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1503, i16 noundef zeroext -1, i32 noundef 1) #12
  call void @sys_box(i32 noundef 0, i32 noundef 142, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1504, i16 noundef zeroext -1, i32 noundef 1) #12
  %9 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 8), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 172, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1505, i16 noundef zeroext %9, i32 noundef 1) #12
  %10 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 8), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 190, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1506, i16 noundef zeroext %10, i32 noundef 1) #12
  %11 = load i32, ptr @fm1_crash, align 4, !tbaa !10
  %12 = icmp eq i32 %11, 1129468744
  br i1 %12, label %13, label %22

13:                                               ; preds = %0
  %14 = getelementptr inbounds [24 x i8], ptr %1, i32 0, i32 0
  store i8 80, ptr %14, align 1, !tbaa !48
  %15 = getelementptr inbounds [24 x i8], ptr %1, i32 0, i32 1
  store i8 67, ptr %15, align 1, !tbaa !48
  %16 = getelementptr inbounds [24 x i8], ptr %1, i32 0, i32 2
  store i8 32, ptr %16, align 1, !tbaa !48
  %17 = getelementptr inbounds [24 x i8], ptr %1, i32 0, i32 0
  %18 = getelementptr inbounds i8, ptr %17, i32 3
  %19 = load i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_crash, i32 12), align 4, !tbaa !16
  call void @hexs(ptr noundef %18, i32 noundef %19) #12
  %20 = getelementptr inbounds [24 x i8], ptr %1, i32 0, i32 0
  %21 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 4), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 208, i32 noundef 240, i32 noundef 0, ptr noundef %20, i16 noundef zeroext %21, i32 noundef 1) #12
  br label %22

22:                                               ; preds = %13, %0
  call void @fm1_input_init() #12
  call void @panel_init() #12
  call void @usb_start() #12
  call void @fm1_timer5_start(ptr noundef @isr_timer5, i32 noundef 1) #12
  call void @fm1_guard_lock_top() #12
  call void @fm1_irq_enable_all() #12
  %23 = load i8, ptr getelementptr inbounds nuw (i8, ptr @panel, i32 14), align 2, !tbaa !48
  %24 = zext i8 %23 to i32
  %25 = shl i32 1, %24
  store i32 %25, ptr %3, align 4, !tbaa !13
  %26 = load i8, ptr getelementptr inbounds nuw (i8, ptr @panel, i32 15), align 1, !tbaa !48
  %27 = zext i8 %26 to i32
  %28 = shl i32 1, %27
  store i32 %28, ptr %4, align 4, !tbaa !13
  %29 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  store i32 %29, ptr %2, align 4, !tbaa !13
  br label %30

30:                                               ; preds = %89, %22
  call void @fm1_wdt_feed() #12
  %31 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  call void @usb_retry(i32 noundef %31) #12
  %32 = load i32, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  %33 = icmp ne i32 %32, 0
  br i1 %33, label %34, label %40

34:                                               ; preds = %30
  %35 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %36 = load i32, ptr %2, align 4, !tbaa !13
  %37 = sub i32 %35, %36
  %38 = icmp ugt i32 %37, 10000
  br i1 %38, label %39, label %40

39:                                               ; preds = %34
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  br label %40

40:                                               ; preds = %39, %34, %30
  %41 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_in, i32 4), align 4, !tbaa !374
  %42 = load i32, ptr %3, align 4, !tbaa !13
  %43 = and i32 %41, %42
  %44 = icmp ne i32 %43, 0
  br i1 %44, label %45, label %54

45:                                               ; preds = %40
  %46 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %47 = load i32, ptr %2, align 4, !tbaa !13
  %48 = sub i32 %46, %47
  %49 = icmp ugt i32 %48, 500
  br i1 %49, label %50, label %54

50:                                               ; preds = %45
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  %51 = load i16, ptr getelementptr inbounds nuw (i8, ptr @pal, i32 8), align 2, !tbaa !98
  call void @sys_box(i32 noundef 0, i32 noundef 172, i32 noundef 240, i32 noundef 0, ptr noundef @.str.1507, i16 noundef zeroext %51, i32 noundef 1) #12
  call void @usb_detach() #12
  call void @fm1_delay_ms(i32 noundef 30) #12
  call void @llvm.lifetime.start.p0(ptr %5) #11
  %52 = call i32 @irq_save() #12
  store i32 %52, ptr %5, align 4, !tbaa !13
  call void @fm1_clock_restore() #12
  %53 = load i32, ptr %5, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %53) #12
  call void @llvm.lifetime.end.p0(ptr %5) #11
  call void @fm1_reboot() #12
  br label %54

54:                                               ; preds = %50, %45, %40
  call void @llvm.lifetime.start.p0(ptr %6) #11
  call void @llvm.lifetime.start.p0(ptr %7) #11
  %55 = call i32 @ota_frame_get(ptr noundef %6, ptr noundef %7) #12
  %56 = icmp ne i32 %55, 0
  br i1 %56, label %57, label %63

57:                                               ; preds = %54
  %58 = load ptr, ptr %6, align 4, !tbaa !50
  %59 = load i32, ptr %7, align 4, !tbaa !13
  %60 = call i32 @log_frame(ptr noundef %58, i32 noundef %59) #12
  %61 = icmp ne i32 %60, 0
  br i1 %61, label %62, label %63

62:                                               ; preds = %57
  call void @ota_frame_done() #12
  br label %65

63:                                               ; preds = %57, %54
  %64 = call i32 @ota_service() #12
  br label %65

65:                                               ; preds = %63, %62
  call void @llvm.lifetime.end.p0(ptr %7) #11
  call void @llvm.lifetime.end.p0(ptr %6) #11
  %66 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 94), align 2, !tbaa !1074
  %67 = icmp ne i8 %66, 0
  br i1 %67, label %68, label %74

68:                                               ; preds = %65
  store volatile i8 0, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 94), align 2, !tbaa !1074
  %69 = load i8, ptr @flash_ok, align 1, !tbaa !48
  %70 = icmp ne i8 %69, 0
  br i1 %70, label %71, label %73

71:                                               ; preds = %68
  %72 = call i32 @ota_session() #12
  br label %73

73:                                               ; preds = %71, %68
  br label %74

74:                                               ; preds = %73, %65
  %75 = load volatile i8, ptr getelementptr inbounds nuw (i8, ptr @usb, i32 93), align 1, !tbaa !1075
  %76 = icmp ne i8 %75, 0
  br i1 %76, label %77, label %78

77:                                               ; preds = %74
  call void @enter_uboot(ptr noundef @.str.1492) #12
  br label %78

78:                                               ; preds = %77, %74
  %79 = load volatile i32, ptr getelementptr inbounds nuw (i8, ptr @fm1_in, i32 4), align 4, !tbaa !374
  %80 = load i32, ptr %4, align 4, !tbaa !13
  %81 = and i32 %79, %80
  %82 = icmp ne i32 %81, 0
  br i1 %82, label %83, label %89

83:                                               ; preds = %78
  %84 = load volatile i32, ptr @fm1_ms, align 4, !tbaa !13
  %85 = load i32, ptr %2, align 4, !tbaa !13
  %86 = sub i32 %84, %85
  %87 = icmp ugt i32 %86, 500
  br i1 %87, label %88, label %89

88:                                               ; preds = %83
  call void @enter_uboot(ptr noundef @.str.1491) #12
  br label %89

89:                                               ; preds = %88, %83, %78
  br label %30
}

define internal void @enter_uboot(ptr noundef %0) #0 {
  %2 = alloca ptr, align 4
  %3 = alloca i32, align 4
  store ptr %0, ptr %2, align 4, !tbaa !50
  call void @llvm.lifetime.start.p0(ptr %3) #11
  %4 = call i32 @irq_save() #12
  store i32 %4, ptr %3, align 4, !tbaa !13
  call void @fm1_clock_restore() #12
  %5 = load i32, ptr %3, align 4, !tbaa !13
  call void @irq_restore(i32 noundef %5) #12
  call void @llvm.lifetime.end.p0(ptr %3) #11
  call void @fm1_audio_stop() #12
  call void @lcd_fill(i32 noundef 0, i32 noundef 0, i32 noundef 240, i32 noundef 240, i16 noundef zeroext 0) #12
  %6 = load ptr, ptr %2, align 4, !tbaa !50
  call void @sys_box(i32 noundef 0, i32 noundef 110, i32 noundef 240, i32 noundef 0, ptr noundef %6, i16 noundef zeroext -1, i32 noundef 1) #12
  call void @fm1_delay_ms(i32 noundef 20) #12
  call void @usb_detach() #12
  call void @fm1_delay_ms(i32 noundef 30) #12
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  call void @radio_clean_exit() #12
  call void @fm1_enter_uboot() #12
  ret void
}

define internal void @ota_commit(ptr noundef %0) #0 {
  %2 = alloca ptr, align 4
  store ptr %0, ptr %2, align 4, !tbaa !50
  call void @radio_clean_exit() #12
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 8), align 4, !tbaa !1059
  store i32 0, ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 4), align 4, !tbaa !1058
  call void @usb_detach() #12
  call void @fm1_delay_ms(i32 noundef 30) #12
  %3 = load ptr, ptr %2, align 4, !tbaa !50
  call void @fm1_enter_update(ptr noundef %3) #12
  ret void
}

package com.jhstudio.imageconverter;

import android.content.ClipData;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtActivity;

import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

// 自定义 Android 主 Activity：接收系统相册/文件管理器通过 SEND / SEND_MULTIPLE 分享的图片并转发给 C++ 层
public class MainActivity extends QtActivity
{
    private static final String TAG = "JHMainActivity";
    private static final Object PENDING_LOCK = new Object();
    private static final List<String> PENDING_SHARED_URIS = new ArrayList<>();

    // 由 C++ 层在运行时通过 registerNativeMethods 动态注册，用于热启动即时唤醒队列导入
    private static native void nativeOnSharedImagesReceived();

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);
        // 冷启动时先缓存分享 URI，待 C++ 控制器就绪后统一拉取
        handleIncomingIntent(getIntent(), false);
    }

    @Override
    protected void onNewIntent(Intent intent)
    {
        super.onNewIntent(intent);
        setIntent(intent);
        // 热启动时缓存并主动通知 C++ 控制器立即导入
        handleIncomingIntent(intent, true);
    }

    // 原子取出并清空全部待导入的分享图片 URI（供 C++ 层通过 JNI 调用）
    public static String[] consumePendingSharedUris()
    {
        synchronized(PENDING_LOCK)
        {
            if(PENDING_SHARED_URIS.isEmpty())
            {
                return new String[0];
            }
            String[] result = PENDING_SHARED_URIS.toArray(new String[0]);
            PENDING_SHARED_URIS.clear();
            return result;
        }
    }

    // 解析系统分享 Intent 中的图片 URI，去重后入队并清理 Intent 防止配置变更时重复导入
    private void handleIncomingIntent(Intent intent, boolean notifyNative)
    {
        if(intent == null)
        {
            return;
        }

        String action = intent.getAction();
        if(!Intent.ACTION_SEND.equals(action) && !Intent.ACTION_SEND_MULTIPLE.equals(action))
        {
            return;
        }

        Set<String> collected = new LinkedHashSet<>();

        if(Intent.ACTION_SEND.equals(action))
        {
            Uri uri = getStreamUriExtra(intent);
            if(uri != null)
            {
                collected.add(uri.toString());
            }
        }
        else
        {
            ArrayList<Uri> uris = getStreamUriListExtra(intent);
            if(uris != null)
            {
                for(Uri uri : uris)
                {
                    if(uri != null)
                    {
                        collected.add(uri.toString());
                    }
                }
            }
        }

        // 部分应用会将多选图片放在 ClipData 而非 EXTRA_STREAM 中，此处做兜底提取
        ClipData clipData = intent.getClipData();
        if(clipData != null)
        {
            for(int i = 0; i < clipData.getItemCount(); ++i)
            {
                Uri uri = clipData.getItemAt(i).getUri();
                if(uri != null)
                {
                    collected.add(uri.toString());
                }
            }
        }

        if(collected.isEmpty())
        {
            return;
        }

        synchronized(PENDING_LOCK)
        {
            for(String uriStr : collected)
            {
                if(!PENDING_SHARED_URIS.contains(uriStr))
                {
                    PENDING_SHARED_URIS.add(uriStr);
                }
            }
        }

        // 标记已消费，避免界面重建时重复导入同一批分享图片
        intent.setAction(Intent.ACTION_MAIN);
        intent.removeExtra(Intent.EXTRA_STREAM);
        intent.setClipData(null);

        Log.i(TAG, "收到系统分享图片，数量: " + collected.size());

        if(notifyNative)
        {
            try
            {
                nativeOnSharedImagesReceived();
            }
            catch(UnsatisfiedLinkError e)
            {
                Log.w(TAG, "原生回调尚未注册，将在初始化完成后延迟拉取: " + e.getMessage());
            }
        }
    }

    // 兼容 Android 13+ 新旧 API 读取单个 EXTRA_STREAM Uri
    @SuppressWarnings("deprecation")
    private static Uri getStreamUriExtra(Intent intent)
    {
        if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        {
            return intent.getParcelableExtra(Intent.EXTRA_STREAM, Uri.class);
        }
        return intent.getParcelableExtra(Intent.EXTRA_STREAM);
    }

    // 兼容 Android 13+ 新旧 API 读取多个 EXTRA_STREAM Uri 列表
    @SuppressWarnings("deprecation")
    private static ArrayList<Uri> getStreamUriListExtra(Intent intent)
    {
        if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        {
            return intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM, Uri.class);
        }
        return intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
    }
}

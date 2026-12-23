package com.jhstudio.imageconverter;

import android.Manifest;
import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

// Android 存储与系统意图桥接工具类：供 C++ 层通过 JNI 调用 MediaStore、SAF、分享面板与权限申请
public final class StorageBridge
{
    private static final String TAG = "JHStorageBridge";
    private static final String ALBUM_FOLDER = "JHImageConverter";
    private static final int REQUEST_CODE_MEDIA = 1001;

    private StorageBridge()
    {
    }

    // 解析 content:// URI 的人类可读文件名
    public static String getDisplayName(Context context, String uriString)
    {
        if(context == null || uriString == null || uriString.isEmpty())
        {
            return "";
        }

        Uri uri = Uri.parse(uriString);
        Cursor cursor = null;
        try
        {
            cursor = context.getContentResolver().query(
                uri,
                new String[]{OpenableColumns.DISPLAY_NAME},
                null,
                null,
                null
            );
            if(cursor != null && cursor.moveToFirst())
            {
                int index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if(index >= 0)
                {
                    String name = cursor.getString(index);
                    if(name != null && !name.isEmpty())
                    {
                        return name;
                    }
                }
            }
        }
        catch(Exception e)
        {
            Log.w(TAG, "读取 URI 显示文件名失败: " + e.getMessage());
        }
        finally
        {
            if(cursor != null)
            {
                cursor.close();
            }
        }

        String last = uri.getLastPathSegment();
        return last != null ? last : "";
    }

    // 将转换后的图片字节写入系统相册 Pictures/JHImageConverter 并返回真实 content:// URI
    public static String saveToGallery(Context context, String fileName, String mimeType, byte[] data)
    {
        if(context == null || fileName == null || fileName.isEmpty() || data == null)
        {
            return "";
        }

        // Android 10+ 使用 MediaStore 分区存储写入
        if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q)
        {
            ContentResolver resolver = context.getContentResolver();
            ContentValues values = new ContentValues();
            values.put(MediaStore.Images.Media.DISPLAY_NAME, fileName);
            values.put(MediaStore.Images.Media.MIME_TYPE, mimeType);
            values.put(
                MediaStore.Images.Media.RELATIVE_PATH,
                Environment.DIRECTORY_PICTURES + File.separator + ALBUM_FOLDER
            );
            values.put(MediaStore.Images.Media.IS_PENDING, 1);

            Uri itemUri = resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values);
            if(itemUri == null)
            {
                Log.e(TAG, "MediaStore 插入记录失败: " + fileName);
                return "";
            }

            try(OutputStream out = resolver.openOutputStream(itemUri))
            {
                if(out == null)
                {
                    resolver.delete(itemUri, null, null);
                    return "";
                }
                out.write(data);
                out.flush();
            }
            catch(Exception e)
            {
                Log.e(TAG, "写入 MediaStore 输出流失败: " + e.getMessage());
                resolver.delete(itemUri, null, null);
                return "";
            }

            values.clear();
            values.put(MediaStore.Images.Media.IS_PENDING, 0);
            resolver.update(itemUri, values, null, null);
            return itemUri.toString();
        }

        // Android 9 及以下回退到公共 Pictures 目录
        try
        {
            File dir = new File(
                Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES),
                ALBUM_FOLDER
            );
            if(!dir.exists() && !dir.mkdirs())
            {
                return "";
            }

            File outFile = new File(dir, fileName);
            // 避免旧版系统下同名文件被悄悄覆盖
            if(outFile.exists())
            {
                String base = fileName;
                String ext = "";
                int dot = fileName.lastIndexOf('.');
                if(dot > 0)
                {
                    base = fileName.substring(0, dot);
                    ext = fileName.substring(dot);
                }
                for(int idx = 1; idx < 10000; ++idx)
                {
                    File candidate = new File(dir, base + "_" + idx + ext);
                    if(!candidate.exists())
                    {
                        outFile = candidate;
                        break;
                    }
                }
            }
            try(FileOutputStream fos = new FileOutputStream(outFile))
            {
                fos.write(data);
                fos.flush();
            }

            Intent scanIntent = new Intent(Intent.ACTION_MEDIA_SCANNER_SCAN_FILE, Uri.fromFile(outFile));
            context.sendBroadcast(scanIntent);
            return Uri.fromFile(outFile).toString();
        }
        catch(Exception e)
        {
            Log.e(TAG, "写入旧版相册目录失败: " + e.getMessage());
            return "";
        }
    }

    // 将转换后的图片字节写入 SAF 选择的目录树 URI
    public static String saveToTreeUri(
        Context context,
        String treeUriString,
        String fileName,
        String mimeType,
        byte[] data)
    {
        if(context == null || treeUriString == null || fileName == null || data == null)
        {
            return "";
        }

        try
        {
            ContentResolver resolver = context.getContentResolver();
            Uri treeUri = Uri.parse(treeUriString);
            String docId = DocumentsContract.getTreeDocumentId(treeUri);
            Uri parentDocUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
            Uri targetUri = DocumentsContract.createDocument(resolver, parentDocUri, mimeType, fileName);
            if(targetUri == null)
            {
                Log.e(TAG, "SAF 创建目标文档失败: " + fileName);
                return "";
            }

            try(OutputStream out = resolver.openOutputStream(targetUri))
            {
                if(out == null)
                {
                    tryDeleteDocument(resolver, targetUri);
                    return "";
                }
                out.write(data);
                out.flush();
            }
            catch(Exception e)
            {
                Log.e(TAG, "写入 SAF 输出流失败: " + e.getMessage());
                tryDeleteDocument(resolver, targetUri);
                return "";
            }
            return targetUri.toString();
        }
        catch(Exception e)
        {
            Log.e(TAG, "写入 SAF 目录失败: " + e.getMessage());
            return "";
        }
    }

    // 拉起系统分享面板分享输出图片
    public static boolean shareImage(Context context, String uriOrPath, String mimeType)
    {
        if(context == null || uriOrPath == null || uriOrPath.isEmpty())
        {
            return false;
        }

        try
        {
            Uri uri = uriOrPath.startsWith("content://") || uriOrPath.startsWith("file://")
                ? Uri.parse(uriOrPath)
                : Uri.fromFile(new File(uriOrPath));

            Intent sendIntent = new Intent(Intent.ACTION_SEND);
            sendIntent.setType((mimeType != null && !mimeType.isEmpty()) ? mimeType : "image/*");
            sendIntent.putExtra(Intent.EXTRA_STREAM, uri);
            sendIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);

            Intent chooser = Intent.createChooser(sendIntent, "分享图片");
            if(!(context instanceof Activity))
            {
                chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            }
            context.startActivity(chooser);
            return true;
        }
        catch(Exception e)
        {
            Log.e(TAG, "拉起系统分享失败: " + e.getMessage());
            return false;
        }
    }

    // 打开系统相册
    public static boolean openGallery(Context context)
    {
        if(context == null)
        {
            return false;
        }

        try
        {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, "image/*");
            if(!(context instanceof Activity))
            {
                intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            }
            context.startActivity(intent);
            return true;
        }
        catch(Exception e)
        {
            Log.w(TAG, "打开系统相册失败: " + e.getMessage());
            return false;
        }
    }

    // 检查并申请必要的图片读取/保存权限
    public static boolean requestStoragePermissions(Context context)
    {
        if(context == null)
        {
            return false;
        }

        List<String> needed = new ArrayList<>();
        if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        {
            boolean hasFull = context.checkSelfPermission(Manifest.permission.READ_MEDIA_IMAGES)
                == PackageManager.PERMISSION_GRANTED;
            // Android 14+ 兼容“仅允许访问所选照片”部分授权模式，不重复弹窗打扰用户
            boolean hasSelected = Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE
                && context.checkSelfPermission(Manifest.permission.READ_MEDIA_VISUAL_USER_SELECTED)
                    == PackageManager.PERMISSION_GRANTED;
            if(!hasFull && !hasSelected)
            {
                needed.add(Manifest.permission.READ_MEDIA_IMAGES);
                if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
                {
                    needed.add(Manifest.permission.READ_MEDIA_VISUAL_USER_SELECTED);
                }
            }
        }
        else
        {
            if(context.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                != PackageManager.PERMISSION_GRANTED)
            {
                needed.add(Manifest.permission.READ_EXTERNAL_STORAGE);
            }
            if(Build.VERSION.SDK_INT <= Build.VERSION_CODES.P &&
                context.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                    != PackageManager.PERMISSION_GRANTED)
            {
                needed.add(Manifest.permission.WRITE_EXTERNAL_STORAGE);
            }
        }

        if(needed.isEmpty())
        {
            return true;
        }

        if(context instanceof Activity)
        {
            Activity activity = (Activity) context;
            activity.requestPermissions(needed.toArray(new String[0]), REQUEST_CODE_MEDIA);
            return false;
        }

        return false;
    }

    // 安全清理 SAF 写入失败后残留的空文档
    private static void tryDeleteDocument(ContentResolver resolver, Uri documentUri)
    {
        try
        {
            DocumentsContract.deleteDocument(resolver, documentUri);
        }
        catch(Exception e)
        {
            Log.w(TAG, "清理失败的 SAF 文档异常: " + e.getMessage());
        }
    }
}

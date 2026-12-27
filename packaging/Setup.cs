using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Windows.Forms;

class CourseInstaller {
    static void Extract(string root) {
        Directory.CreateDirectory(root);
        using(var data=Assembly.GetExecutingAssembly().GetManifestResourceStream("package.zip"))
        using(var zip=new ZipArchive(data,ZipArchiveMode.Read)) {
            foreach(var item in zip.Entries) {
                var dest=Path.GetFullPath(Path.Combine(root,item.FullName));
                if(!dest.StartsWith(root+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("安装路径错误");
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                if(item.Name.Length>0)item.ExtractToFile(dest);
            }
        }
    }
    [STAThread]
    static int Main(string[] args) {
        bool verify=args.Length==1 && args[0]=="--verify";
        try {
            string parent=verify?Environment.CurrentDirectory:Path.Combine(Environment.GetFolderPath(
                Environment.SpecialFolder.LocalApplicationData),"Programs","AdScaleSystem");
            string root=Path.Combine(parent,"P1-"+Guid.NewGuid().ToString("N").Substring(0,10));
            if(!verify && MessageBox.Show("安装到当前用户目录并创建开始菜单快捷方式？\n"+root+
                "\n不修改已有数据库。","AD 量表评估系统",MessageBoxButtons.OKCancel)!=DialogResult.OK)return 0;
            Extract(root);
            var exe=Path.Combine(root,"ad-scale-system.exe");
            var check=new ProcessStartInfo(exe,"--check-install");
            check.WorkingDirectory=root;
            check.UseShellExecute=false;
            check.EnvironmentVariables["PATH"]=Environment.SystemDirectory+";"+Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            foreach(var key in new[]{"QT_PLUGIN_PATH","QT_QPA_PLATFORM_PLUGIN_PATH","QML2_IMPORT_PATH","QT_QPA_PLATFORM","QT_ROOT"})
                check.EnvironmentVariables.Remove(key);
            using(var app=Process.Start(check)){
                if(!app.WaitForExit(45000)||app.ExitCode!=0)throw new Exception("安装自检未通过");
            }
            if(verify)return 0;
            dynamic shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
            var folder=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs),"AD 量表评估系统");
            Directory.CreateDirectory(folder);
            var names=new[]{"AD 量表系统 - 临时体验","AD 量表系统 - 临床演示","AD 量表系统 - 正式运行"};
            var options=new[]{"--trial","--clinic-demo",""};
            for(int i=0;i<3;i++){
                dynamic shortcut=shell.CreateShortcut(Path.Combine(folder,names[i]+".lnk"));
                shortcut.TargetPath=exe;
                shortcut.WorkingDirectory=root;
                shortcut.Arguments=options[i];
                shortcut.Save();
            }
            MessageBox.Show("自检通过，请在开始菜单选择“AD 量表系统 - 临时体验”。\n程序目录："+root,"安装完成");
            return 0;
        }catch(Exception e){
            if(!verify)MessageBox.Show(e.Message,"安装失败");
            return 1;
        }
    }
}

#include "qemu_backend.h"
#include "host_capabilities.h"
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>
#include <utility>
QemuBackend::QemuBackend(QString exe,QObject *p):QObject(p),m_executable(std::move(exe)){
 if(m_executable.isEmpty()){
#ifdef Q_OS_WIN
 m_executable=QStandardPaths::findExecutable(QStringLiteral("qemu-system-x86_64.exe"));
#else
 m_executable=QStandardPaths::findExecutable(QStringLiteral("qemu-system-x86_64"));
#endif
 }}
QemuBackend::~QemuBackend(){auto all=m_sessions;for(auto s:all){QObject::disconnect(s->process,nullptr,this,nullptr);QObject::disconnect(s->timer,nullptr,this,nullptr);s->timer->stop();if(s->process->state()!=QProcess::NotRunning){s->process->kill();s->process->waitForFinished(1000);}delete s;}}
bool QemuBootAssets::isConfigured() const
{
 return !ovmfCode.isEmpty() || !ovmfVars.isEmpty() || !openCoreDisk.isEmpty() || !systemDisk.isEmpty();
}
bool QemuBootAssets::isValid(QString *reason) const
{
 const auto fail=[reason](const QString &v){if(reason)*reason=v;return false;};
 if(!isConfigured()){
  if(!installerIso.trimmed().isEmpty())
   return fail(QStringLiteral("Installer ISO requires OVMF, OpenCore, and a system disk to be configured first."));
  if(reason)reason->clear();
  return true;
 }
 const struct { const char *label; const QString *path; } items[]={
  {"OVMF code",&ovmfCode},{"OVMF variables",&ovmfVars},{"OpenCore disk",&openCoreDisk},{"system disk",&systemDisk}};
 for(const auto &item:items){
  const QFileInfo info(*item.path);
  if(item.path->trimmed().isEmpty() || !info.exists() || !info.isFile())
   return fail(QStringLiteral("%1 file was not found: %2").arg(QString::fromLatin1(item.label),*item.path));
  if(info.size() <= 0 || !info.isReadable())
   return fail(QStringLiteral("%1 file is empty or unreadable: %2").arg(QString::fromLatin1(item.label),*item.path));
  if((item.path == &ovmfVars || item.path == &systemDisk) && !info.isWritable())
   return fail(QStringLiteral("%1 file is not writable: %2").arg(QString::fromLatin1(item.label),*item.path));
 }
 if(!installerIso.trimmed().isEmpty()){
  const QFileInfo isoInfo(installerIso);
  if(!isoInfo.exists() || !isoInfo.isFile())
   return fail(QStringLiteral("Installer ISO file was not found: %1").arg(installerIso));
  if(isoInfo.size() <= 0 || !isoInfo.isReadable())
   return fail(QStringLiteral("Installer ISO file is empty or unreadable: %1").arg(installerIso));
 }
 if(reason)reason->clear();
 return true;
}
QString QemuBackend::id()const{return QStringLiteral("qemu");}
QString QemuBackend::displayName()const{return QStringLiteral("QEMU (%1)").arg(m_accelerator.toUpper());}
bool QemuBackend::isAvailable(QString *r)const{QFileInfo f(m_executable);if(m_executable.isEmpty()||!f.exists()||!f.isFile()){if(r)*r=QStringLiteral("qemu-system-x86_64 was not found on PATH.");return false;}if(r)r->clear();return true;}
VmRuntimeState QemuBackend::state(const QString &id)const{auto i=m_sessions.constFind(id);return i==m_sessions.cend()?m_final.value(id,VmRuntimeState::Stopped):(*i)->state;}
void QemuBackend::setAccelerator(const QString &a)
{
 const auto value = a.trimmed().toLower();
 if (!m_sessions.isEmpty())
  return;
#ifdef Q_OS_WIN
 if (value == QStringLiteral("whpx") || value == QStringLiteral("tcg"))
  m_accelerator = value;
#elif defined(Q_OS_LINUX)
 if (value == QStringLiteral("kvm") || value == QStringLiteral("tcg"))
  m_accelerator = value;
#else
 if (value == QStringLiteral("tcg"))
  m_accelerator = value;
#endif
}
static QString qemuOptionPath(QString path)
{
 path.replace(QLatin1Char(','),QStringLiteral(",,"));
 return path;
}

static QString openCoreDiskFormat(const QString &path)
{
 return QFileInfo(path).suffix().compare(QStringLiteral("vhdx"), Qt::CaseInsensitive) == 0
     ? QStringLiteral("vhdx")
     : QStringLiteral("raw");
}
QString QemuBackend::formatProcessExitDiagnostic(int exitCode, QProcess::ExitStatus status,
                                                     const QString &standardError)
{
 QString message = QStringLiteral("QEMU exited before QMP was ready (exit code %1, %2).")
                       .arg(exitCode)
                       .arg(status == QProcess::NormalExit ? QStringLiteral("normal exit")
                                                           : QStringLiteral("crash"));
 const QString details = standardError.trimmed();
 if (!details.isEmpty())
  message += QStringLiteral("\nQEMU stderr:\n%1").arg(details.left(2000));
 return message;
}
QStringList QemuBackend::buildArguments(const VmConfig &c,const QString &a){return buildArguments(c,a,QemuBootAssets{});}
QStringList QemuBackend::buildArguments(const VmConfig &c,const QString &a,const QemuBootAssets &assets)
{
 QStringList args={"-name",c.name,"-machine","q35","-accel",a,"-cpu","Haswell-noTSX","-smp",QStringLiteral("cpus=%1,sockets=1,cores=%1,threads=1").arg(c.cpuCores),"-m",QString::number(c.memoryMiB),"-nodefaults","-monitor","none","-serial","none","-parallel","none","-no-reboot"};
 if(assets.isConfigured()){
  args << "-display" << "default" << "-vga" << "std";
  args << "-device" << "qemu-xhci,id=usb";
  args << "-device" << "usb-kbd,bus=usb.0";
  args << "-device" << "usb-tablet,bus=usb.0";
  args << "-netdev" << "user,id=net0";
  args << "-device" << "e1000-82545em,netdev=net0";
  args << "-drive" << QStringLiteral("if=pflash,format=raw,unit=0,readonly=on,file=%1").arg(qemuOptionPath(assets.ovmfCode));
  args << "-drive" << QStringLiteral("if=pflash,format=raw,unit=1,file=%1").arg(qemuOptionPath(assets.ovmfVars));
  args << "-drive" << QStringLiteral("if=none,id=opencore,format=%1,readonly=on,file=%2")
             .arg(openCoreDiskFormat(assets.openCoreDisk), qemuOptionPath(assets.openCoreDisk));
  args << "-device" << "ide-hd,bus=ide.2,drive=opencore,bootindex=1";
  args << "-drive" << QStringLiteral("if=none,id=system,format=qcow2,file=%1").arg(qemuOptionPath(assets.systemDisk));
  if(!assets.installerIso.trimmed().isEmpty()){
   args << "-drive" << QStringLiteral("if=none,id=installer,media=cdrom,readonly=on,format=raw,file=%1").arg(qemuOptionPath(assets.installerIso));
   args << "-device" << "ide-cd,bus=ide.1,drive=installer,bootindex=2";
  }
  args << "-device" << (assets.installerIso.trimmed().isEmpty()
      ? QStringLiteral("ide-hd,bus=ide.3,drive=system,bootindex=2")
      : QStringLiteral("ide-hd,bus=ide.3,drive=system,bootindex=3"));
  args << "-boot" << "menu=on";
 } else {
  args << "-display" << "none";
 }
 args << "-qmp" << "stdio";
 return args;
}
void QemuBackend::startAsync(const VmConfig &c,Completion done){
 QemuBootAssets assets;
 assets.ovmfCode = c.ovmfCodePath;
 assets.ovmfVars = c.ovmfVarsPath;
 assets.openCoreDisk = c.openCoreDiskPath;
 assets.systemDisk = c.systemDiskPath;
 assets.installerIso = c.installerIsoPath;
 QString e;if(!c.isValid(&e)||!isAvailable(&e)||!assets.isValid(&e)){if(done)done({false,e});return;}
#ifdef Q_OS_LINUX
 {
  const LinuxMemoryInfo memory = readLinuxMemoryInfo();
  const quint64 reserveMiB = qMax<quint64>(2048, memory.totalMiB / 5);
  if (!canAllocateGuestMemory(memory, static_cast<quint64>(c.memoryMiB),
                              reserveMiB, &e)) {
   if(done)done({false,e});
   return;
  }
 }
#endif
 if(m_sessions.contains(c.id)){if(done)done({false,QStringLiteral("A QEMU process already exists for this VM.")});return;}
 auto s=new Session;s->start=std::move(done);s->process=new QProcess(this);s->timer=new QTimer(this);s->timer->setSingleShot(true);m_sessions.insert(c.id,s);m_final.remove(c.id);
 connect(s->process,&QProcess::readyReadStandardOutput,this,[this,id=c.id,s]{readQmp(id,s);});
 connect(s->process,&QProcess::readyReadStandardError,this,[s]{s->diagnostic+=QString::fromLocal8Bit(s->process->readAllStandardError());if(s->diagnostic.size()>4096)s->diagnostic=s->diagnostic.right(4096);});
 connect(s->process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,id=c.id,s](int n,QProcess::ExitStatus x){processFinished(id,s,n,x);});
 connect(s->process,&QProcess::errorOccurred,this,[this,id=c.id,s](QProcess::ProcessError x){if(x==QProcess::FailedToStart){finishStart(id,s,{false,s->process->errorString()});remove(id,s);}});
 connect(s->timer,&QTimer::timeout,this,[this,id=c.id,s]{if(s->stopping){s->process->kill();}else{finishStart(id,s,{false,QStringLiteral("Timed out waiting for QMP handshake.")});s->process->kill();}});
 s->process->setProgram(m_executable);s->process->setArguments(buildArguments(c,m_accelerator,assets));s->process->setProcessChannelMode(QProcess::SeparateChannels);s->process->start();s->timer->start(15000);
}
void QemuBackend::stopAsync(const QString &id,Completion done){auto s=m_sessions.value(id,nullptr);if(!s||s->state!=VmRuntimeState::Running||s->stopping){if(done)done({false,QStringLiteral("No confirmed running QEMU process.")});return;}s->stopping=true;s->state=VmRuntimeState::Stopping;s->stop=std::move(done);s->timer->start(5000);send(s,R"({"execute":"quit","id":3})");}
void QemuBackend::readQmp(const QString &id,Session *s){s->buffer+=s->process->readAllStandardOutput();for(;;){auto n=s->buffer.indexOf('\n');if(n<0)break;auto line=s->buffer.left(n).trimmed();s->buffer.remove(0,n+1);if(!line.isEmpty())message(id,s,line);}}
void QemuBackend::message(const QString &id,Session *s,const QByteArray &line){QJsonParseError p;auto d=QJsonDocument::fromJson(line,&p);if(p.error!=QJsonParseError::NoError||!d.isObject())return;auto o=d.object();if(o.contains("QMP")){if(!s->greeted){s->greeted=true;send(s,R"({"execute":"qmp_capabilities","id":1})");}return;}int n=o.value("id").toInt(-1);if(n==1){if(o.contains("error")){finishStart(id,s,{false,QStringLiteral("QMP capability negotiation failed.")});s->process->kill();}else send(s,R"({"execute":"query-status","id":2})");}else if(n==2){auto st=o.value("return").toObject().value("status").toString();if(st=="running"){s->timer->stop();s->state=VmRuntimeState::Running;finishStart(id,s,{true,QStringLiteral("QEMU process is running; guest OS boot has not been verified.")});}else{finishStart(id,s,{false,QStringLiteral("QEMU did not report running status.")});s->process->kill();}}}
void QemuBackend::finishStart(const QString &id,Session *s,const BackendResult &r){if(s->startDone)return;s->startDone=true;if(!r.success)s->state=VmRuntimeState::Error;auto cb=std::move(s->start);if(cb)cb(r);Q_UNUSED(id);}
void QemuBackend::processFinished(const QString &id,Session *s,int code,QProcess::ExitStatus ex){s->diagnostic+=QString::fromLocal8Bit(s->process->readAllStandardError());if(s->diagnostic.size()>4096)s->diagnostic=s->diagnostic.right(4096);s->timer->stop();if(!s->startDone)finishStart(id,s,{false,formatProcessExitDiagnostic(code,ex,s->diagnostic)});if(s->stopping){auto cb=std::move(s->stop);if(cb)cb({true,code==0&&ex==QProcess::NormalExit?QStringLiteral("QEMU stopped cleanly."):QStringLiteral("QEMU exited after stop request.")});m_final.insert(id,VmRuntimeState::Stopped);}else m_final.insert(id,VmRuntimeState::Stopped);remove(id,s);}
void QemuBackend::remove(const QString &id,Session *s){if(m_sessions.value(id)!=s)return;m_sessions.remove(id);s->timer->stop();s->timer->deleteLater();s->process->deleteLater();delete s;}
void QemuBackend::send(Session *s,const QByteArray &v){if(s->process->state()!=QProcess::NotRunning){s->process->write(v+'\n');}}

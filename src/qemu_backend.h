#pragma once
#include "virtualization_backend.h"
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
class QTimer;

struct QemuBootAssets
{
 QString ovmfCode;
 QString ovmfVars;
 QString openCoreDisk;
 QString systemDisk;
 QString installerIso;
 bool isConfigured() const;
 bool isValid(QString *reason=nullptr) const;
};
class QemuBackend final : public QObject, public VirtualizationBackend {
 Q_OBJECT
public:
 explicit QemuBackend(QString executable={}, QObject *parent=nullptr);
 ~QemuBackend() override;
 QString id() const override;
 QString displayName() const override;
 bool isAvailable(QString *reason=nullptr) const override;
 VmRuntimeState state(const QString &vmId) const override;
 void startAsync(const VmConfig &, Completion) override;
 void stopAsync(const QString &, Completion) override;
 void setAccelerator(const QString &);
 bool refreshExecutable(const QString &executable) {
  if (!m_sessions.isEmpty()) return false;
  m_executable = executable;
  return true;
 }
 static QStringList buildArguments(const VmConfig &, const QString &);
 static QStringList buildArguments(const VmConfig &, const QString &, const QemuBootAssets &);
 static QString formatProcessExitDiagnostic(int exitCode, QProcess::ExitStatus status,
                                            const QString &standardError);
private:
 struct Session { QProcess *process=nullptr; QTimer *timer=nullptr; QByteArray buffer; Completion start,stop; VmRuntimeState state=VmRuntimeState::Starting; bool greeted=false,stopping=false,startDone=false; QString diagnostic; };
 void readQmp(const QString &,Session *);
 void message(const QString &,Session *,const QByteArray &);
 void finishStart(const QString &,Session *,const BackendResult &);
 void processFinished(const QString &,Session *,int,QProcess::ExitStatus);
 void remove(const QString &,Session *);
 void send(Session *,const QByteArray &);
 QString m_executable,m_accelerator=QStringLiteral("tcg");
 QHash<QString,Session*> m_sessions;
 QHash<QString,VmRuntimeState> m_final;
};

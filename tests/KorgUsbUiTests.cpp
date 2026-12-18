// P-USB.3 / P-USB.3b - testes de UI do KORG USB com drive simulado em pasta temporaria.
// Nenhum hardware, nenhum MIDI/SysEx: so copia de arquivo e widgets reais.
#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "core/KorgStyleModel.hpp"
#include "core/SetStyleImporter.hpp"
#include "midi/MidiSecurityTypes.hpp"
#include "ui/MainWindow.hpp"
#include "ui/dialogs/KorgUsbTransferDialog.hpp"
#include "ui/ThemeLoader.hpp"
#include "ui/lcd/BrowserView.hpp"
#include "ui/lcd/KbdSetView.hpp"
#include "ui/lcd/LcdPanel.hpp"
#include "ui/lcd/MenuView.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <functional>
#include <iostream>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QPixmap>
#include <map>
#include <QLineEdit>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStorageInfo>
#include <windows.h>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace prosound;
using ui::KorgUsbTransferDialog;
using ui::BrowserView;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool cond, const QString& msg) {
    ++g_checks;
    if (cond) {
        std::cout << "[PASS] " << msg.toStdString() << "\n";
    } else {
        ++g_failures;
        std::cout << "[FAIL] " << msg.toStdString() << "\n";
    }
}

enum Page { kHome = 0, kSend = 1, kRecv = 2, kProgress = 3, kDone = 4 };

QString fixturePath() {
    const QStringList candidates = {
        QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY"),
        QDir::currentPath() + QStringLiteral("/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY"),
    };
    for (const QString& c : candidates) {
        if (QFile::exists(c)) return c;
    }
    return QString();
}

QByteArray readBytes(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray("<<missing>>");
    return f.readAll();
}

void writeBytes(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(data);
    f.close();
}

bool anyPartRec(const QString& dirPath) {
    QDir d(dirPath);
    if (!d.exists()) return false;
    if (!d.entryList({QStringLiteral("*.part")}, QDir::Files).isEmpty()) return true;
    for (const QString& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (anyPartRec(d.filePath(sub))) return true;
    }
    return false;
}

int countRec(const QString& dirPath, const QString& needle) {
    QDir d(dirPath);
    if (!d.exists()) return 0;
    int n = 0;
    for (const QString& f : d.entryList(QDir::Files)) {
        if (f.contains(needle) && !f.endsWith(QStringLiteral(".meta.json"))) ++n;
    }
    for (const QString& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        n += countRec(d.filePath(sub), needle);
    }
    return n;
}

int styFilesIn(const QString& dirPath) {
    QDir d(dirPath);
    if (!d.exists()) return 0;
    return d.entryList({QStringLiteral("*.STY")}, QDir::Files).size();
}

template <typename Pred>
bool waitFor(Pred pred, int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (pred()) return true;
        QTest::qWait(20);
    }
    return pred();
}

// Agenda uma acao sobre a janela modal que aparecer (QMessageBox, QInputDialog...).
void onNextModal(std::function<void(QWidget*)> fn, int delayMs = 50) {
    QTimer::singleShot(delayMs, [fn]() { fn(QApplication::activeModalWidget()); });
}

void answerConfirmSend() {
    QTimer* poll = new QTimer;
    poll->setInterval(50);
    QObject::connect(poll, &QTimer::timeout, [poll]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box && box->windowTitle() == QStringLiteral("Confirmar envio")) {
            poll->stop();
            poll->deleteLater();
            if (box->button(QMessageBox::Yes)) box->button(QMessageBox::Yes)->click();
        }
    });
    poll->start();
}

void answerBoxByText(const QString& text) {
    onNextModal([text](QWidget* w) {
        auto* box = qobject_cast<QMessageBox*>(w);
        if (!box) {
            check(false, QStringLiteral("modal esperado (QMessageBox) com botao \"%1\"").arg(text));
            return;
        }
        for (QAbstractButton* b : box->buttons()) {
            if (b->text().contains(text)) {
                b->click();
                return;
            }
        }
        check(false, QStringLiteral("botao \"%1\" nao existe no QMessageBox").arg(text));
    });
}

void answerBoxStandard(QMessageBox::StandardButton which) {
    onNextModal([which](QWidget* w) {
        auto* box = qobject_cast<QMessageBox*>(w);
        if (!box || !box->button(which)) {
            check(false, QStringLiteral("QMessageBox com botao padrao esperado"));
            return;
        }
        box->button(which)->click();
    });
}

void answerInputDialog(const QString& value) {
    onNextModal([value](QWidget* w) {
        auto* in = qobject_cast<QInputDialog*>(w);
        if (!in) {
            check(false, QStringLiteral("QInputDialog esperado"));
            return;
        }
        in->setTextValue(value);
        in->accept();
    });
}

QPushButton* btn(QWidget* root, const char* name) {
    return root ? root->findChild<QPushButton*>(QString::fromLatin1(name)) : nullptr;
}
QRadioButton* rb(QWidget* root, const char* name) {
    return root ? root->findChild<QRadioButton*>(QString::fromLatin1(name)) : nullptr;
}
QLineEdit* le(QWidget* root, const char* name) {
    return root ? root->findChild<QLineEdit*>(QString::fromLatin1(name)) : nullptr;
}
QLabel* lbl(QWidget* root, const char* name) {
    return root ? root->findChild<QLabel*>(QString::fromLatin1(name)) : nullptr;
}
QComboBox* cmb(QWidget* root, const char* name) {
    return root ? root->findChild<QComboBox*>(QString::fromLatin1(name)) : nullptr;
}
QListWidget* lst(QWidget* root, const char* name) {
    return root ? root->findChild<QListWidget*>(QString::fromLatin1(name)) : nullptr;
}
QColor dominantColor(const QImage& im) {
    std::map<QRgb, int> hist;
    for (int y = 0; y < im.height(); ++y) {
        for (int x = 0; x < im.width(); ++x) ++hist[im.pixel(x, y)];
    }
    QRgb best = 0;
    int bn = -1;
    for (const auto& kv : hist) {
        if (kv.second > bn) {
            bn = kv.second;
            best = kv.first;
        }
    }
    return QColor(qRed(best), qGreen(best), qBlue(best));
}

int pageOf(QWidget* root) {
    auto* s = root ? root->findChild<QStackedWidget*>() : nullptr;
    return s ? s->currentIndex() : -1;
}

void setupDriveSetWithBank(const QString& driveRoot, const QString& fixture) {
    QDir().mkpath(driveRoot + QStringLiteral("/MeuSet.SET/STYLE"));
    QFile::copy(fixture, driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01.STY"));
}

QList<core::SetStyleEntry> bankEntries(const QString& setDir) {
    QList<core::SetStyleEntry> out;
    for (const core::SetBankInfo& b : core::SetStyleImporter::scanSetDirectory(setDir)) {
        if (b.bankName.compare(QStringLiteral("FAVORITE01"), Qt::CaseInsensitive) == 0) out = b.styles;
    }
    return out;
}

KorgUsbTransferDialog::Prefill emptyPrefill() { return KorgUsbTransferDialog::Prefill(); }

// ---------------------------------------------------------------- dialog: LIVE / tocando / home

void testHomeLockLive() {
    QTemporaryDir proj;
    const QString reason = QStringLiteral("Indisponivel em LIVE - mude para LAB.");
    KorgUsbTransferDialog dlg([]() { return false; }, [reason]() { return reason; }, proj.path(), {},
                              emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    check(btn(&dlg, "usbHomeSendBtn") && !btn(&dlg, "usbHomeSendBtn")->isEnabled(),
          "LIVE: botao Enviar desabilitado na home");
    check(btn(&dlg, "usbHomeRecvBtn") && !btn(&dlg, "usbHomeRecvBtn")->isEnabled(),
          "LIVE: botao Receber desabilitado na home");
    check(lbl(&dlg, "usbHomeStatusLabel") && lbl(&dlg, "usbHomeStatusLabel")->text() == reason,
          "LIVE: motivo exibido no status da home");
}

void testHomeLockPlaying() {
    QTemporaryDir proj;
    const QString reason = QStringLiteral("De STOP antes de transferir (ritmo tocando).");
    KorgUsbTransferDialog dlg([]() { return false; }, [reason]() { return reason; }, proj.path(), {},
                              emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    check(btn(&dlg, "usbHomeSendBtn") && !btn(&dlg, "usbHomeSendBtn")->isEnabled(),
          "tocando: Enviar desabilitado");
    check(lbl(&dlg, "usbHomeStatusLabel") && lbl(&dlg, "usbHomeStatusLabel")->text().contains("STOP"),
          "tocando: pede STOP no status");
}

void testHomeUnlocked() {
    QTemporaryDir proj;
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {},
                              emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    check(btn(&dlg, "usbHomeSendBtn")->isEnabled() && btn(&dlg, "usbHomeRecvBtn")->isEnabled(),
          "LAB parado: Enviar e Receber habilitados");
    check(lbl(&dlg, "usbHomeStatusLabel")->text().isEmpty(), "LAB parado: sem mensagem de bloqueio");
}

QString fixtureBank(const QString& name) {
    const QString dir = QFileInfo(fixturePath()).absolutePath();
    const QString p = dir + QStringLiteral("/") + name;
    return QFile::exists(p) ? p : QString();
}

void makeSlotItem(const QString& projRoot, const QString& fileName, const QString& srcSty,
                  int internalIndex, const QString& styleName) {
    const QString slotDir = projRoot + QStringLiteral("/imports/styles/user_1/slot_1");
    QDir().mkpath(slotDir);
    QFile::copy(srcSty, slotDir + QStringLiteral("/") + fileName);
    QJsonObject meta;
    meta[QStringLiteral("styleName")] = styleName;
    meta[QStringLiteral("bankName")] = QFileInfo(srcSty).completeBaseName();
    meta[QStringLiteral("internalIndex")] = internalIndex;
    meta[QStringLiteral("slotIndex")] = 0;
    meta[QStringLiteral("bpm")] = 0;
    meta[QStringLiteral("bpmManual")] = false;
    writeBytes(slotDir + QStringLiteral("/") + fileName + QStringLiteral(".meta.json"),
               QJsonDocument(meta).toJson(QJsonDocument::Compact));
}

KorgUsbTransferDialog::Prefill sendPrefill(const QString& projRoot, const QString& itemFile,
                                           int internalIndex, const QString& styleName) {
    KorgUsbTransferDialog::Prefill pf;
    pf.mode = KorgUsbTransferDialog::Mode::Send;
    pf.userIndex = 0;
    pf.slotIndex = 0;
    pf.absSlot = 0;
    pf.styleFilePath = projRoot + QStringLiteral("/imports/styles/user_1/slot_1/") + itemFile;
    pf.styleName = styleName;
    pf.internalIndex = internalIndex;
    return pf;
}

int driveBankStyleCount(const QString& driveRoot, const QString& setName, const QString& bankFile) {
    core::KorgStyleBank b;
    if (!b.loadFromFile(driveRoot + QStringLiteral("/") + setName + QStringLiteral("/STYLE/") + bankFile)) return -1;
    return b.styleSummaries().size();
}
QStringList driveBankNames(const QString& driveRoot, const QString& setName, const QString& bankFile) {
    core::KorgStyleBank b;
    b.loadFromFile(driveRoot + QStringLiteral("/") + setName + QStringLiteral("/STYLE/") + bankFile);
    QStringList out;
    for (const core::KorgStyleSummary& s : b.styleSummaries()) out << s.name;
    return out;
}

// ---------------------------------------------------------------- dialog: Enviar (3 modos)

void testSendMode1Single() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12,
                                          QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    check(pageOf(&dlg) == kSend, "modo 1: abre em Enviar");
    check(rb(&dlg, "usbModeSingle") && rb(&dlg, "usbModeSingle")->isChecked(), "modo 1: padrao = So o selecionado");
    check(lst(&dlg, "usbSendRhythmList") && !lst(&dlg, "usbSendRhythmList")->isVisible(),
          "modo 1: sem lista/checkbox");
    check(lbl(&dlg, "usbSendInfoLabel") &&
              lbl(&dlg, "usbSendInfoLabel")->text().contains(QStringLiteral("Acustico 2")) &&
              lbl(&dlg, "usbSendInfoLabel")->text().contains(QStringLiteral("MEUSET.STY")),
          "modo 1: resumo 'Enviar: Acustico 2 → MEUSET.STY'");
    check(lbl(&dlg, "usbSendSingleHint") && lbl(&dlg, "usbSendSingleHint")->isVisible(),
          "modo 1: area de dica de altura fixa (sem pulo de layout)");
    check(cmb(&dlg, "usbSendUserCombo") && !cmb(&dlg, "usbSendUserCombo")->isVisible(),
          "modo 1: combo User travado/oculto");
    check(cmb(&dlg, "usbSendSlotCombo") && !cmb(&dlg, "usbSendSlotCombo")->isVisible(),
          "modo 1: combo Slot travado/oculto");
    check(lbl(&dlg, "usbSendOriginLabel") && lbl(&dlg, "usbSendOriginLabel")->isVisible() &&
              lbl(&dlg, "usbSendOriginLabel")->text().contains(QStringLiteral("Slot 1")),
          "modo 1: origem exibida como texto (User 1 · Slot 1 — ...)");
    check(lbl(&dlg, "usbSendSoundNote") &&
              lbl(&dlg, "usbSendSoundNote")->text().contains(QStringLiteral("sons precisam já estar")),
          "aviso de sons sempre visivel na tela");
    check(btn(&dlg, "usbSendStartBtn")->isEnabled(), "com drive+SET: Enviar habilitado");

    answerConfirmSend();
    btn(&dlg, "usbSendStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "modo 1: concluiu");
    const QString dest = drive.path() + QStringLiteral("/MeuSet.SET/STYLE/MEUSET.STY");
    check(QFile::exists(dest), "modo 1: banco MEUSET.STY no drive");
    check(driveBankStyleCount(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET.STY")) == 1,
          "modo 1: banco novo tem 1 ritmo (nao 22)");
    check(driveBankNames(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET.STY")) ==
              QStringList{QStringLiteral("Acustico 2")},
          "modo 1: nome do ritmo no banco novo");
    check(!anyPartRec(drive.path()), "modo 1: nenhum .part");
}


void testSendDefaultNameFromSlotAndInlineValidation() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
    // nome do Slot = SERTANEJO -> nome padrao do banco = SERTANEJO.STY
    writeBytes(proj.path() + QStringLiteral("/imports/styles/user_1/categories.json"),
               QByteArray("{\"0\":\"SERTANEJO\"}"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    check(le(&dlg, "usbSendDestName") &&
              le(&dlg, "usbSendDestName")->text() == QStringLiteral("SERTANEJO.STY"),
          "nome padrao do banco vem do nome do Slot (SERTANEJO.STY)");
    check(lbl(&dlg, "usbSendOriginLabel")->text().contains(QStringLiteral("SERTANEJO")),
          "origem mostra Slot 1 — SERTANEJO");
    check(lbl(&dlg, "usbSendInfoLabel")->text().contains(QStringLiteral("SERTANEJO.STY")),
          "resumo usa o nome do banco destino");

    // nome invalido -> borda vermelha; valido -> limpa
    le(&dlg, "usbSendDestName")->setText(QStringLiteral("a/b"));
    QTest::qWait(20);
    check(le(&dlg, "usbSendDestName")->property("validationError").toBool(),
          "nome invalido: validacao inline (borda vermelha)");
    le(&dlg, "usbSendDestName")->setText(QStringLiteral("MEUSET"));
    QTest::qWait(20);
    check(!le(&dlg, "usbSendDestName")->property("validationError").toBool(),
          "nome valido (sem .STY, normalizado): validacao inline limpa");

    // edicao manual nao e sobrescrita ao trocar o Slot
    le(&dlg, "usbSendDestName")->setText(QStringLiteral("MEU BANCO.STY"));
    le(&dlg, "usbSendDestName")->textEdited(QStringLiteral("MEU BANCO.STY"));
    cmb(&dlg, "usbSendSlotCombo")->setCurrentIndex(1);
    QTest::qWait(20);
    check(le(&dlg, "usbSendDestName")->text() == QStringLiteral("MEU BANCO.STY"),
          "edicao manual nao e sobrescrita ao trocar o Slot");
}

void testSendMode2Multi() {
    const QString fav = fixturePath();
    const QString f2 = fixtureBank(QStringLiteral("FAVORITE02.STY"));
    const QString u1 = fixtureBank(QStringLiteral("USER01.STY"));
    if (f2.isEmpty() || u1.isEmpty()) {
        std::cout << "[skip] FAVORITE02/USER01 ausentes (modo 2)\n";
        return;
    }
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    makeSlotItem(proj.path(), QStringLiteral("A 1.STY"), fav, 12, QStringLiteral("Acustico 2"));
    makeSlotItem(proj.path(), QStringLiteral("B 1.STY"), f2, 2, QStringLiteral("Flavio Jose"));
    makeSlotItem(proj.path(), QStringLiteral("C 1.STY"), u1, 5, QStringLiteral("02 Vaneira Samba"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("A 1.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    rb(&dlg, "usbModeMulti")->click();
    QTest::qWait(40);
    check(cmb(&dlg, "usbSendUserCombo")->isVisible() && cmb(&dlg, "usbSendSlotCombo")->isVisible(),
          "modo 2: combos de origem visiveis");
    QListWidget* list = lst(&dlg, "usbSendRhythmList");
    check(list && list->isVisible() && list->count() == 3, "modo 2: lista do Slot com 3 ritmos");
    check(list->item(0)->checkState() == Qt::Checked, "modo 2: pre-marcado so o selecionado");
    check(list->item(1)->checkState() == Qt::Unchecked && list->item(2)->checkState() == Qt::Unchecked,
          "modo 2: os outros desmarcados");
    list->item(1)->setCheckState(Qt::Checked);
    list->item(2)->setCheckState(Qt::Checked);
    QTest::qWait(20);
    check(lbl(&dlg, "usbSendCountLabel")->text().contains(QStringLiteral("3 ritmo")),
          "modo 2: contador 3 ritmos");

    answerConfirmSend();
    btn(&dlg, "usbSendStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "modo 2: concluiu");
    check(driveBankStyleCount(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET.STY")) == 3,
          "modo 2: banco novo tem 3 ritmos");
    check(driveBankNames(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET.STY")) ==
              QStringList({QStringLiteral("Acustico 2"), QStringLiteral("Flavio Jose"),
                           QStringLiteral("02 Vaneira Samba")}),
          "modo 2: ordem = ordem do Slot");
}

void testSendMode3All() {
    const QString fav = fixturePath();
    const QString f2 = fixtureBank(QStringLiteral("FAVORITE02.STY"));
    if (f2.isEmpty()) {
        std::cout << "[skip] FAVORITE02 ausente (modo 3)\n";
        return;
    }
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    makeSlotItem(proj.path(), QStringLiteral("A 1.STY"), fav, 12, QStringLiteral("Acustico 2"));
    makeSlotItem(proj.path(), QStringLiteral("B 1.STY"), f2, 2, QStringLiteral("Flavio Jose"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("A 1.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    rb(&dlg, "usbModeAll")->click();
    QTest::qWait(40);
    QListWidget* list = lst(&dlg, "usbSendRhythmList");
    check(list && list->count() == 2 && list->item(0)->checkState() == Qt::Checked &&
              list->item(1)->checkState() == Qt::Checked,
          "modo 3: todos do Slot marcados");
    check(lbl(&dlg, "usbSendCountLabel")->text().contains(QStringLiteral("2 ritmo")),
          "modo 3: contador bate com a lista");

    answerConfirmSend();
    btn(&dlg, "usbSendStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "modo 3: concluiu");
    check(driveBankStyleCount(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET.STY")) == 2,
          "modo 3: banco novo tem 2 ritmos");
}

void testSendRulesBlocking() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    makeSlotItem(proj.path(), QStringLiteral("A 1.STY"), fav, 12, QStringLiteral("Acustico 2"));
    makeSlotItem(proj.path(), QStringLiteral("B 1.STY"), fav, 12, QStringLiteral("Acustico 2")); // nome repetido
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("A 1.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    rb(&dlg, "usbModeMulti")->click();
    QTest::qWait(40);
    QListWidget* list = lst(&dlg, "usbSendRhythmList");
    // nenhum marcado
    list->item(0)->setCheckState(Qt::Unchecked);
    QTest::qWait(10);
    btn(&dlg, "usbSendStartBtn")->click();
    check(lbl(&dlg, "usbSendErrorLabel")->text().contains(QStringLiteral("Nenhum ritmo marcado")),
          "regra: nenhum marcado nao envia");
    check(!QFile::exists(drive.path() + QStringLiteral("/MeuSet.SET/STYLE/MEUSET.STY")), "regra: nada copiado");

    // nome repetido -> avisa; responder Nao cancela
    list->item(0)->setCheckState(Qt::Checked);
    list->item(1)->setCheckState(Qt::Checked);
    QTest::qWait(20);
    answerBoxStandard(QMessageBox::No);
    btn(&dlg, "usbSendStartBtn")->click();
    check(lbl(&dlg, "usbSendErrorLabel")->text().contains(QStringLiteral("cancelado")),
          "regra: nome repetido confirmado com Nao cancela");
    check(!QFile::exists(drive.path() + QStringLiteral("/MeuSet.SET/STYLE/MEUSET.STY")), "regra: nada copiado (repetido)");
}

void testSendOverLimitBlocked() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
    for (int i = 0; i < core::KorgStyleBankBuilder::kMaxStylesPerBank + 1; ++i) {
        makeSlotItem(proj.path(), QStringLiteral("R%1.STY").arg(i, 2, 10, QLatin1Char('0')), fav, 12,
                     QStringLiteral("Acustico %1").arg(i));
    }
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("R00.STY"), 12, QStringLiteral("Acustico 0")));
    dlg.show();
    QTest::qWait(60);
    rb(&dlg, "usbModeAll")->click();
    QTest::qWait(40);
    btn(&dlg, "usbSendStartBtn")->click();
    check(lbl(&dlg, "usbSendErrorLabel")->text().contains(QStringLiteral("Limite")),
          "regra: acima de 48 bloqueia com mensagem de limite");
    check(!QFile::exists(drive.path() + QStringLiteral("/MeuSet.SET/STYLE/MEUSET.STY")), "regra: nada copiado (limite)");
}

void testSendConflictAtDestination() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    const QString dir = drive.path() + QStringLiteral("/MeuSet.SET/STYLE");
    QDir().mkpath(dir);
    writeBytes(dir + QStringLiteral("/MEUSET.STY"), QByteArray("ANTIGO"));
    makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);

    answerBoxByText(QStringLiteral("Cancelar"));
    btn(&dlg, "usbSendStartBtn")->click();
    check(readBytes(dir + QStringLiteral("/MEUSET.STY")) == QByteArray("ANTIGO"), "conflito Cancelar: destino intacto");
    check(!QFile::exists(dir + QStringLiteral("/MEUSET (2).STY")), "conflito Cancelar: sem copia");
    check(pageOf(&dlg) == kSend, "conflito Cancelar: permanece em Enviar");

    answerBoxByText(QStringLiteral("Manter os dois"));
    answerConfirmSend();
    btn(&dlg, "usbSendStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "conflito Manter os dois: concluiu");
    check(readBytes(dir + QStringLiteral("/MEUSET.STY")) == QByteArray("ANTIGO"), "conflito KeepBoth: original intacto");
    check(driveBankStyleCount(drive.path(), QStringLiteral("MeuSet.SET"), QStringLiteral("MEUSET (2).STY")) == 1,
          "conflito KeepBoth: copia em MEUSET (2).STY");
}

void testSendNewSetAndRejectInvalidNames() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path()); // drive sem SET
    makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    check(cmb(&dlg, "usbSendSetCombo") && cmb(&dlg, "usbSendSetCombo")->count() == 0,
          "drive sem SET: lista de destino vazia");
    check(!btn(&dlg, "usbSendStartBtn")->isEnabled(), "sem SET: Enviar desabilitado");
    check(cmb(&dlg, "usbSendSetCombo")->placeholderText().contains(QStringLiteral("Nenhum SET no drive")),
          "sem SET: ajuda no combo (Nenhum SET no drive — use + Novo SET…)");
    check(btn(&dlg, "usbSendNewSetBtn")->isEnabled(), "com drive: + Novo SET habilitado");

    const QStringList badNames = {QStringLiteral("../x"), QStringLiteral("Meu\\x"),
                                  QStringLiteral("Meu:x"), QStringLiteral("   ")};
    const QStringList driveBefore = QDir(drive.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
    for (const QString& bad : badNames) {
        answerInputDialog(bad);
        btn(&dlg, "usbSendNewSetBtn")->click();
        check(lbl(&dlg, "usbSendErrorLabel")->text().contains(QStringLiteral("inválido")),
              QStringLiteral("novo SET \"%1\" rejeitado").arg(bad));
    }
    check(QDir(drive.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) == driveBefore,
          "nomes invalidos: nada criado");

    answerInputDialog(QStringLiteral("NovoSet"));
    btn(&dlg, "usbSendNewSetBtn")->click();
    check(cmb(&dlg, "usbSendSetCombo")->currentText() == QStringLiteral("NovoSet.SET"),
          "novo SET valido entra como NovoSet.SET");
    check(btn(&dlg, "usbSendStartBtn")->isEnabled(), "SET valido: Enviar habilitado");
    answerConfirmSend();
    btn(&dlg, "usbSendStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "SET novo: concluiu");
    check(QFile::exists(drive.path() + QStringLiteral("/NovoSet.SET/STYLE/MEUSET.STY")),
          "SET novo: banco em NovoSet.SET/STYLE/");
}

// ---------------------------------------------------------------- dialog: Receber

void testReceiveAllBanksFromDrive() {
    const QString fixture = fixturePath();
    QTemporaryDir drive, proj;
    setupDriveSetWithBank(drive.path(), fixture);
    const int expected = bankEntries(drive.path() + QStringLiteral("/MeuSet.SET")).size();
    check(expected == 22, QStringLiteral("fixture FAVORITE01 tem 22 ritmos (lidos: %1)").arg(expected));

    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()}, emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    QSignalSpy spy(&dlg, &KorgUsbTransferDialog::browserRefreshRequested);
    btn(&dlg, "usbHomeRecvBtn")->click();
    check(pageOf(&dlg) == kRecv, "Receber: abre a pagina de bancos do drive");
    QListWidget* banks = lst(&dlg, "usbRecvBanksList");
    check(banks && banks->count() == 1, "Receber: lista mostra 1 banco do drive");
    if (!banks || banks->count() < 1) return;
    banks->item(0)->setCheckState(Qt::Checked);
    btn(&dlg, "usbRecvStartBtn")->click();
    check(pageOf(&dlg) == kProgress, "Receber: pagina de progresso visivel durante a copia");
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "Receber: concluiu");
    const QString slot = proj.path() + QStringLiteral("/imports/styles/user_1/slot_1");
    check(styFilesIn(slot) == expected, QStringLiteral("Receber: %1 arquivos em user_1/slot_1").arg(styFilesIn(slot)));
    check(spy.count() == 1 && spy.at(0).at(0).toInt() == 0 && spy.at(0).at(1).toInt() == 0,
          "Receber: browser atualizado (browserRefreshRequested(0,0))");
    check(!anyPartRec(proj.path()), "Receber: nenhum .part no projeto");
    check(!anyPartRec(drive.path()), "Receber: nenhum .part no drive");
}

void testReceiveConflictOverwriteMakesBackup() {
    const QString fixture = fixturePath();
    QTemporaryDir drive, proj;
    setupDriveSetWithBank(drive.path(), fixture);
    const auto entries = bankEntries(drive.path() + QStringLiteral("/MeuSet.SET"));
    check(!entries.isEmpty(), "fixture com entradas");
    if (entries.isEmpty()) return;
    const QString name = entries.first().styleName;
    const QString slot = proj.path() + QStringLiteral("/imports/styles/user_1/slot_1");
    writeBytes(slot + QStringLiteral("/") + name + QStringLiteral(".STY"), QByteArray("ANTIGO"));

    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()}, emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    btn(&dlg, "usbHomeRecvBtn")->click();
    lst(&dlg, "usbRecvBanksList")->item(0)->setCheckState(Qt::Checked);
    answerBoxByText(QStringLiteral("Sobrescrever"));
    btn(&dlg, "usbRecvStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "Receber com conflito: concluiu");
    check(readBytes(slot + QStringLiteral("/") + name + QStringLiteral(".STY")) != QByteArray("ANTIGO"),
          "Receber Sobrescrever: arquivo substituido");
    check(countRec(proj.path() + QStringLiteral("/imports/styles/_backups"), name + QStringLiteral(".STY.bak-")) == 1,
          "Receber Sobrescrever: backup datado criado antes da troca");
}

void testReceiveAbortsWhenDriveMissing() {
    const QString fixture = fixturePath();
    QTemporaryDir drive, proj;
    setupDriveSetWithBank(drive.path(), fixture);
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()}, emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    btn(&dlg, "usbHomeRecvBtn")->click();
    lst(&dlg, "usbRecvBanksList")->item(0)->setCheckState(Qt::Checked);
    QDir(drive.path()).removeRecursively();
    btn(&dlg, "usbRecvStartBtn")->click();
    check(pageOf(&dlg) == kRecv, "drive sumiu antes: permanece na pagina Receber");
    check(lbl(&dlg, "usbRecvErrorLabel")->text().contains("KORG não encontrado"),
          "drive sumiu antes: erro claro (KORG não encontrado)");
    check(styFilesIn(proj.path() + QStringLiteral("/imports/styles/user_1/slot_1")) == 0,
          "drive sumiu antes: nenhum arquivo criado");
    check(!anyPartRec(proj.path()), "drive sumiu antes: nenhum .part");
}

// ---------------------------------------------------------------- dialog: Receber substituindo

void testReplaceSlotItemKeepsPositionAndBackup() {
    const QString fixture = fixturePath();
    QTemporaryDir drive, proj;
    setupDriveSetWithBank(drive.path(), fixture);
    const auto entries = bankEntries(drive.path() + QStringLiteral("/MeuSet.SET"));
    check(entries.size() == 22, "replace: fixture com 22 ritmos");
    if (entries.size() != 22) return;
    const core::SetStyleEntry pick = entries.at(5);

    const QString slot = proj.path() + QStringLiteral("/imports/styles/user_1/slot_1");
    const QString target = slot + QStringLiteral("/Ballada 2.STY");
    writeBytes(target, QByteArray("ANTIGO"));
    writeBytes(target + QStringLiteral(".meta.json"), QByteArray("{}"));

    KorgUsbTransferDialog::Prefill pf;
    pf.mode = KorgUsbTransferDialog::Mode::Replace;
    pf.userIndex = 0;
    pf.slotIndex = 0;
    pf.absSlot = 0;
    pf.styleFilePath = target;
    pf.bankName = QStringLiteral("FAVORITE01");
    pf.styleName = pick.styleName;
    pf.internalIndex = pick.internalIndex;
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()}, pf);
    dlg.show();
    QTest::qWait(60);
    QSignalSpy spy(&dlg, &KorgUsbTransferDialog::itemReplaced);

    check(pageOf(&dlg) == kRecv, "replace: abre direto na pagina Receber");
    check(cmb(&dlg, "usbRecvUserCombo") && !cmb(&dlg, "usbRecvUserCombo")->isEnabled(),
          "replace: User travado");
    check(cmb(&dlg, "usbRecvSlotCombo") && !cmb(&dlg, "usbRecvSlotCombo")->isEnabled(),
          "replace: Slot travado (nao muda de Slot)");
    QListWidget* list = lst(&dlg, "usbRecvBanksList");
    check(list && list->currentRow() >= 0 && list->currentItem()->text().contains(pick.styleName),
          "replace: ritmo com mesmo bankName + internalIndex pre-selecionado");
    check(list && list->currentRow() >= 0 && list->currentItem()->text().contains(QStringLiteral("ritmo %1)").arg(pick.internalIndex)),
          "replace: internalIndex do item selecionado confere");
    check(btn(&dlg, "usbRecvStartBtn")->text() == QStringLiteral("Substituir"), "replace: botao Substituir");

    // Cancelar na confirmacao: nada muda, sem backup
    answerBoxStandard(QMessageBox::No);
    btn(&dlg, "usbRecvStartBtn")->click();
    check(readBytes(target) == QByteArray("ANTIGO"), "replace nao confirmado: conteudo intacto");
    check(countRec(proj.path() + QStringLiteral("/imports/styles/_backups"), QStringLiteral(".bak-")) == 0,
          "replace nao confirmado: sem backup");
    check(pageOf(&dlg) == kRecv, "replace nao confirmado: permanece em Receber");

    // Confirmar: substitui, backup datado, mesma posicao, sem item extra
    answerBoxStandard(QMessageBox::Yes);
    btn(&dlg, "usbRecvStartBtn")->click();
    check(waitFor([&]() { return pageOf(&dlg) == kDone; }, 20000), "replace confirmado: concluiu");
    check(readBytes(target) == readBytes(fixture), "replace: conteudo da posicao trocado pelo banco do drive");
    const QJsonObject meta = QJsonDocument::fromJson(readBytes(target + QStringLiteral(".meta.json"))).object();
    check(meta.value(QStringLiteral("internalIndex")).toInt() == pick.internalIndex,
          "replace: meta.internalIndex do ritmo escolhido");
    check(countRec(proj.path() + QStringLiteral("/imports/styles/_backups"), QStringLiteral("Ballada 2.STY.bak-")) == 1,
          "replace: backup datado do conteudo anterior");
    check(styFilesIn(slot) == 1 && QFile::exists(target), "replace: nenhum item extra, mesmo nome de arquivo");
    check(spy.count() == 1 && spy.at(0).at(2).toInt() == 0, "replace: itemReplaced(user,slot,absSlot=0) emitido");
    check(!anyPartRec(proj.path()) && !anyPartRec(drive.path()), "replace: nenhum .part");
}

void testReplaceAbortsWhenDriveMissing() {
    const QString fixture = fixturePath();
    QTemporaryDir drive, proj;
    setupDriveSetWithBank(drive.path(), fixture);
    const auto entries = bankEntries(drive.path() + QStringLiteral("/MeuSet.SET"));
    if (entries.size() != 22) { check(false, "replace drive-missing: fixture"); return; }
    const QString slot = proj.path() + QStringLiteral("/imports/styles/user_1/slot_1");
    const QString target = slot + QStringLiteral("/Ballada 2.STY");
    writeBytes(target, QByteArray("ANTIGO"));
    KorgUsbTransferDialog::Prefill pf;
    pf.mode = KorgUsbTransferDialog::Mode::Replace;
    pf.userIndex = 0;
    pf.slotIndex = 0;
    pf.absSlot = 0;
    pf.styleFilePath = target;
    pf.bankName = QStringLiteral("FAVORITE01");
    pf.internalIndex = entries.at(3).internalIndex;
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()}, pf);
    dlg.show();
    QTest::qWait(60);
    QDir(drive.path()).removeRecursively();
    btn(&dlg, "usbRecvStartBtn")->click();
    check(lbl(&dlg, "usbRecvErrorLabel") && lbl(&dlg, "usbRecvErrorLabel")->text().contains("KORG não encontrado"),
          "replace drive sumiu: erro claro");
    check(readBytes(target) == QByteArray("ANTIGO"), "replace drive sumiu: posicao anterior intacta");
    check(!anyPartRec(proj.path()), "replace drive sumiu: nenhum .part");
}

void testLiveBlocksReceiveAndReplace() {
    QTemporaryDir proj;
    const QString reason = QStringLiteral("Indisponivel em LIVE - mude para LAB.");
    KorgUsbTransferDialog::Prefill pf;
    pf.mode = KorgUsbTransferDialog::Mode::Replace;
    pf.userIndex = 0;
    pf.slotIndex = 0;
    pf.absSlot = 0;
    pf.styleFilePath = proj.path() + QStringLiteral("/x.STY");
    KorgUsbTransferDialog dlg([]() { return false; }, [reason]() { return reason; }, proj.path(), {}, pf);
    dlg.show();
    QTest::qWait(60);
    check(btn(&dlg, "usbRecvStartBtn") && !btn(&dlg, "usbRecvStartBtn")->isEnabled(),
          "LIVE: Substituir desabilitado");
    check(lbl(&dlg, "usbHomeStatusLabel") && lbl(&dlg, "usbHomeStatusLabel")->text() == reason,
          "LIVE: motivo exibido");
}

// ---------------------------------------------------------------- MainWindow: botoes do Style Play

void testStyleBrowserButtons() {
    const QString fixture = fixturePath();
    QDir(QDir::currentPath() + QStringLiteral("/imports")).removeRecursively();
    QDir().mkpath(QDir::currentPath() + QStringLiteral("/imports"));
    const QString slotDir = QDir::currentPath() + QStringLiteral("/imports/styles/user_1/slot_1");
    QDir().mkpath(slotDir);
    QFile::copy(fixture, slotDir + QStringLiteral("/Ballada 2.STY"));
    writeBytes(slotDir + QStringLiteral("/Ballada 2.STY.meta.json"),
               QByteArray("{\"bankName\":\"FAVORITE01\",\"styleName\":\"Ballada 2\",\"internalIndex\":5,"
                          "\"slotIndex\":0,\"bpm\":0,\"bpmManual\":false}"));

    core::ArrangerCore core;
    audio::AudioEngine audio(core);
    ui::MainWindow win(core, audio);
    QTemporaryDir drive;
    setupDriveSetWithBank(drive.path(), fixture);
    win.setKorgUsbDriveRootsOverride({drive.path()});
    win.show();
    win.setOperationMode(midi::OperationMode::Laboratory);
    win.setSimulateNoKorg(true);
    QTest::qWait(60);

    ui::LcdPanel* lcd = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* p = qobject_cast<ui::LcdPanel*>(w)) { lcd = p; break; }
    }
    check(lcd != nullptr, "LcdPanel encontrado");
    if (!lcd) return;
    BrowserView* stb = lcd->styleBrowser();
    check(stb != nullptr, "browser de estilos encontrado");
    if (!stb) return;
    QPushButton* bSend = btn(stb, "btnSendToKorg");
    QPushButton* bRecv = btn(stb, "btnRecvFromKorg");
    check(bSend && bRecv, "botoes btnSendToKorg / btnRecvFromKorg existem e sao ligados");
    if (!bSend || !bRecv) return;

    // Abre a pagina Style Play como o usuario (KbdSetView -> styleBoxClicked -> lcdStack indice 2)
    if (lcd->kbdSetView()) {
        auto* styleBox = lcd->kbdSetView()->findChild<QPushButton*>();
        if (styleBox) {
            emit lcd->kbdSetView()->styleBoxClicked();
            QTest::qWait(120);
        }
    }
    check(bSend->isVisible() && bRecv->isVisible(),
          "Style Play aberta: botoes Enviar p/ KORG e Receber do KORG visiveis na barra de acoes");
    check(bSend->geometry().width() > 40 && bRecv->geometry().width() > 40,
          QStringLiteral("Style Play aberta: botoes com tamanho real (%1x%2, %3x%4)")
              .arg(bSend->geometry().width()).arg(bSend->geometry().height())
              .arg(bRecv->geometry().width()).arg(bRecv->geometry().height()));
    QTest::qWait(700);
    check(!bSend->isEnabled() && !bRecv->isEnabled(), "sem selecao do usuario: botoes desabilitados");
    check(!stb->hasUserSelection(), "auto-selecao interna nao conta como escolha do usuario");

    stb->selectAbsSlot(0);
    QTest::qWait(60);
    check(bSend->isEnabled() && bRecv->isEnabled(), "item escolhido em LAB parado: botoes habilitados");

    win.setOperationMode(midi::OperationMode::LiveShow);
    QTest::qWait(700);
    check(!bSend->isEnabled() && !bRecv->isEnabled(), "LIVE: botoes desabilitados");
    check(bSend->toolTip().contains("LIVE"), "LIVE: tooltip explica o bloqueio");
    win.setOperationMode(midi::OperationMode::Laboratory);
    win.setSimulateNoKorg(true);
    QTest::qWait(700);
    check(bSend->isEnabled(), "volta a LAB: habilita de novo");

    win.loadKorgStyleFile(fixture, 0);
    ui::RhythmStrip* strip = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* s = qobject_cast<ui::RhythmStrip*>(w)) { strip = s; break; }
    }
    check(strip != nullptr, "RhythmStrip encontrado");
    if (strip) {
        strip->autoFillButton()->setChecked(false);
        QTest::mouseClick(strip->mainButton(3), Qt::LeftButton);
        QTest::qWait(30);
        QTest::mouseClick(strip->startStopButton(), Qt::LeftButton);
        const bool playing = waitFor([&]() { return win.korgPlaying(); }, 4000);
        check(playing, "ritmo tocando (korgPlaying)");
        QTest::qWait(700);
        check(!bSend->isEnabled() && !bRecv->isEnabled(), "tocando: botoes desabilitados");
        check(bSend->toolTip().contains("STOP"), "tocando: tooltip pede STOP");
        QTest::mouseClick(strip->startStopButton(), Qt::LeftButton);
        check(waitFor([&]() { return !win.korgPlaying(); }, 4000), "STOP: ritmo parado");
        QTest::qWait(700);
        check(bSend->isEnabled(), "STOP: botoes voltam a habilitar");
    }

    // Enviar a partir do selecionado: pre-preenchido no modo "so o selecionado"
    stb->selectAbsSlot(0);
    onNextModal([](QWidget* w) {
        auto* dlg = qobject_cast<KorgUsbTransferDialog*>(w);
        check(dlg != nullptr, "Enviar: dialog aberto pelo botao do Style Play");
        if (!dlg) return;
        check(pageOf(dlg) == kSend, "Enviar: abre direto em Enviar");
        check(rb(dlg, "usbModeSingle") && rb(dlg, "usbModeSingle")->isChecked(),
              "Enviar: modo padrao = So o selecionado");
        check(lbl(dlg, "usbSendInfoLabel") &&
                  lbl(dlg, "usbSendInfoLabel")->text().contains(QStringLiteral("Ballada 2")),
              "Enviar: resumo mostra o ritmo selecionado (Ballada 2)");
        dlg->done(QDialog::Rejected);
    }, 300);
    btn(stb, "btnSendToKorg")->click();
    check(stb->hasUserSelection(), "apos Enviar: selecao mantida");

    // Receber substituindo a posicao 0 pelo ritmo de indice 5 (mesmo bankName + internalIndex)
    const QString target = slotDir + QStringLiteral("/Ballada 2.STY");
    onNextModal([fixture, target, slotDir](QWidget* w) {
        auto* dlg = qobject_cast<KorgUsbTransferDialog*>(w);
        check(dlg != nullptr, "Receber substituindo: dialog aberto pelo botao do Style Play");
        if (!dlg) return;
        check(pageOf(dlg) == kRecv, "Receber substituindo: abre em Receber");
        check(cmb(dlg, "usbRecvUserCombo") && !cmb(dlg, "usbRecvUserCombo")->isEnabled(),
              "Receber substituindo: User travado");
        QListWidget* list = lst(dlg, "usbRecvBanksList");
        onNextModal([](QWidget* box) {
            auto* mb = qobject_cast<QMessageBox*>(box);
            check(mb != nullptr, "confirmacao de substituicao exibida");
            if (mb && mb->button(QMessageBox::Yes)) mb->button(QMessageBox::Yes)->click();
        }, 100);
        btn(dlg, "usbRecvStartBtn")->click();
        check(waitFor([&]() { return pageOf(dlg) == kDone; }, 20000), "Receber substituindo: concluiu");
        dlg->done(QDialog::Accepted);
    }, 300);
    btn(stb, "btnRecvFromKorg")->click();

    const QByteArray after = readBytes(target);
    check(after == readBytes(fixture), "Receber substituindo: posicao 0 = banco do drive");
    check(styFilesIn(slotDir) == 1, "Receber substituindo: sem item extra no slot");
    check(stb->selectedAbsSlot() == 0 && stb->hasUserSelection(), "Receber substituindo: mesma posicao selecionada");
    check(countRec(QDir::currentPath() + QStringLiteral("/imports/styles/_backups"), QStringLiteral("Ballada 2.STY.bak-")) == 1,
          "Receber substituindo: backup datado");
    check(!anyPartRec(QDir::currentPath() + QStringLiteral("/imports")), "Receber substituindo: nenhum .part");
}

} // namespace


void testQssSelectorsMatchObjectNames() {
    QTemporaryDir proj;
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {}, emptyPrefill());
    check(dlg.styleSheet().isEmpty(), "dialog USB sem QSS inline duplicado");
    const QString qss = qApp->styleSheet();
    QRegularExpression re(QStringLiteral("\\w#(korgUsbDialog|usb[A-Za-z_0-9]*)"));
    QStringList missing;
    int seen = 0;
    auto it = re.globalMatch(qss);
    while (it.hasNext()) {
        const QString name = it.next().captured(1);
        ++seen;
        const bool exists = name == dlg.objectName() || dlg.findChild<QWidget*>(name) != nullptr;
        if (!exists) missing << name;
    }
    check(seen > 0 && missing.isEmpty(),
          QStringLiteral("QSS: todos os seletores #nome apontam para objectName existente (%1 seletores, faltando: %2)")
              .arg(seen).arg(missing.join(QStringLiteral(","))));
}

void testAwaitingDriveMessage() {
    QTemporaryDir proj;
    const QString absent = QDir::cleanPath(proj.path() + QStringLiteral("/sem-drive"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {absent}, emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    btn(&dlg, "usbHomeSendBtn")->click();
    check(pageOf(&dlg) == kSend, "aguardando drive: abre Enviar mesmo sem drive");
    check(lbl(&dlg, "usbSendErrorLabel")->text().contains("KORG não encontrado"),
          "aguardando drive: mensagem clara 'KORG não encontrado' e orientacao Media > USB");
    check(!btn(&dlg, "usbSendStartBtn")->isEnabled(), "aguardando drive: Enviar desabilitado");
    check(!btn(&dlg, "usbSendNewSetBtn")->isEnabled(), "aguardando drive: + Novo SET desabilitado");
    check(cmb(&dlg, "usbSendDriveCombo")->placeholderText().contains("Nenhum KORG encontrado"),
          "aguardando drive: combo mostra 'Nenhum KORG encontrado'");
    check(lbl(&dlg, "usbSendSoundNote") != nullptr, "nota de sons presente");
}

void testMenuItemOpensDialog() {
    QDir(QDir::currentPath() + QStringLiteral("/imports")).removeRecursively();
    core::ArrangerCore core;
    audio::AudioEngine audio(core);
    ui::MainWindow win(core, audio);
    win.show();
    QTest::qWait(60);
    ui::LcdPanel* lcd = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* p = qobject_cast<ui::LcdPanel*>(w)) { lcd = p; break; }
    }
    if (!lcd || !lcd->menuView() || !lcd->menuView()->korgUsbButton()) {
        check(false, "menu: botao KORG USB existe no MenuView");
        return;
    }
    check(lcd->menuView()->korgUsbButton()->text().contains("KORG USB"), "menu: item KORG USB presente");
    bool opened = false;
    onNextModal([&opened](QWidget* w) {
        auto* d = qobject_cast<KorgUsbTransferDialog*>(w);
        check(d != nullptr, "menu: clicar no item abre a dialog KORG USB");
        if (d) {
            opened = true;
            check(pageOf(d) == kHome, "menu: dialog abre na home (Enviar/Receber)");
            d->done(QDialog::Rejected);
        }
    }, 300);
    lcd->menuView()->korgUsbButton()->click();
    check(opened, "menu: dialog foi de fato aberta e fechada");
}


void testDriveDetectionExcludesFixedDrives() {
    QTemporaryDir proj;
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {},
                              emptyPrefill());
    dlg.show();
    QTest::qWait(60);
    btn(&dlg, "usbHomeSendBtn")->click();
    QComboBox* combo = cmb(&dlg, "usbSendDriveCombo");
    check(combo != nullptr, "combo de drive presente na pagina Enviar");
    if (!combo) return;
    QStringList listedRoots;
    for (int i = 0; i < combo->count(); ++i) listedRoots << combo->itemData(i).toString();
    int fixedListed = 0;
    bool sawFixed = false;
    for (const QStorageInfo& v : QStorageInfo::mountedVolumes()) {
        if (!v.isValid() || !v.isReady()) continue;
        const QString root = QDir::cleanPath(v.rootPath());
        QString native = QDir::toNativeSeparators(root + QStringLiteral("/"));
        if (GetDriveTypeW(reinterpret_cast<const wchar_t*>(native.utf16())) == DRIVE_FIXED) {
            sawFixed = true;
            if (listedRoots.contains(root) || listedRoots.contains(root + QStringLiteral("/"))) {
                ++fixedListed;
            }
        }
    }
    check(fixedListed == 0, "nenhum disco fixo do PC no combo do KORG (R18: so removivel)");
    if (combo->count() == 0) {
        check(lbl(&dlg, "usbSendErrorLabel")->text().contains("KORG não encontrado"),
              "sem drive removivel: mostra 'KORG não encontrado' (nunca chuta [KORG])");
    } else {
        bool totalShown = false;
        for (int i = 0; i < combo->count(); ++i) {
            if (combo->itemText(i).contains("total:")) totalShown = true;
        }
        check(totalShown, "label do drive mostra o tamanho total");
    }
    Q_UNUSED(sawFixed);
}

void testSendConfirmationShowsDetailsAndCancel() {
    const QString fav = fixturePath();
    QTemporaryDir drive, proj;
    QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET"));
    makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
    KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(),
                              {drive.path()},
                              sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12, QStringLiteral("Acustico 2")));
    dlg.show();
    QTest::qWait(60);
    onNextModal([](QWidget* w) {
        auto* box = qobject_cast<QMessageBox*>(w);
        check(box && box->windowTitle() == QStringLiteral("Confirmar envio"),
              "confirmacao de envio exibida antes de copiar");
        if (!box) return;
        const QString text = box->text();
        check(text.contains(QStringLiteral("Drive:")) && text.contains(QStringLiteral("Pasta destino:")) &&
                  text.contains(QStringLiteral("Banco novo:")),
              "confirmacao mostra drive, pasta destino e nome do banco");
        check(text.contains(QStringLiteral("Ritmos (1)")) && text.contains(QStringLiteral("Acustico 2")),
              "confirmacao mostra a lista exata dos ritmos");
        check(text.contains(QStringLiteral("sons precisam já estar no SET de destino")),
              "confirmacao avisa sobre os sons");
        if (box->button(QMessageBox::No)) box->button(QMessageBox::No)->click();
    }, 300);
    btn(&dlg, "usbSendStartBtn")->click();
    check(pageOf(&dlg) == kSend, "cancelar confirmacao: permanece em Enviar");
    check(lbl(&dlg, "usbSendErrorLabel")->text().contains(QStringLiteral("cancelado")),
          "cancelar confirmacao: mensagem");
    check(!QFile::exists(drive.path() + QStringLiteral("/MeuSet.SET/STYLE/MEUSET.STY")),
          "cancelar confirmacao: nada copiado");
    check(!anyPartRec(drive.path()), "cancelar confirmacao: nenhum .part");
}


void testExportSendScreenshots() {
    const QString outDir = QDir(QDir::currentPath()).filePath(QStringLiteral("usb_ui_proof"));
    QDir().mkpath(outDir);
    const QString fav = fixturePath();

    // Estado 1: sem drive -> Enviar apagado (cinza)
    {
        QTemporaryDir proj;
        const QString absentPath = QDir::cleanPath(proj.path() + QStringLiteral("/sem-drive"));
        makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
        KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {absentPath},
                                  sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12,
                                              QStringLiteral("Acustico 2")));
        dlg.show();
        QTest::qWait(150);
        check(!btn(&dlg, "usbSendStartBtn")->isEnabled(), "print 1: sem drive -> Enviar desabilitado");
        check(qApp->styleSheet().contains(QStringLiteral("[variant=\"primario\"]:disabled")),
              "QSS global tem regra especifica :disabled para variant=primario");
        const QColor c1 = dominantColor(btn(&dlg, "usbSendStartBtn")->grab().toImage());
        check(c1.blue() <= c1.red() + 20 && c1.red() < 60,
              QStringLiteral("print 1: botao Enviar cinza apagado (dominante rgb %1,%2,%3)")
                  .arg(c1.red()).arg(c1.green()).arg(c1.blue()));
        const QString p = outDir + QStringLiteral("/sem_drive.png");
        const bool ok = dlg.grab().save(p);
        check(ok && QFileInfo(p).size() > 2000, "print 1 gerado: " + p);
        std::cout << "SHOT " << p.toStdString() << "\n";
    }
    // Estado 2: com drive -> Enviar azul habilitado
    {
        QTemporaryDir drive, proj;
        QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
        makeSlotItem(proj.path(), QStringLiteral("Acustico 2.STY"), fav, 12, QStringLiteral("Acustico 2"));
        KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {drive.path()},
                                  sendPrefill(proj.path(), QStringLiteral("Acustico 2.STY"), 12,
                                              QStringLiteral("Acustico 2")));
        dlg.show();
        QTest::qWait(150);
        check(btn(&dlg, "usbSendStartBtn")->isEnabled(), "print 2: com drive -> Enviar habilitado");
        const QColor c2 = dominantColor(btn(&dlg, "usbSendStartBtn")->grab().toImage());
        check(c2.blue() > c2.red() + 60,
              QStringLiteral("print 2: botao Enviar azul habilitado (dominante rgb %1,%2,%3)")
                  .arg(c2.red()).arg(c2.green()).arg(c2.blue()));
        const QString p = outDir + QStringLiteral("/com_drive.png");
        const bool ok = dlg.grab().save(p);
        check(ok && QFileInfo(p).size() > 2000, "print 2 gerado: " + p);
        std::cout << "SHOT " << p.toStdString() << "\n";
    }
    // Estado 3: modo Escolher varios com 2 ritmos marcados -> checkbox com check visivel
    {
        QTemporaryDir drive, proj;
        QDir().mkpath(drive.path() + QStringLiteral("/MeuSet.SET/STYLE"));
        makeSlotItem(proj.path(), QStringLiteral("A 1.STY"), fav, 12, QStringLiteral("Acustico 2"));
        makeSlotItem(proj.path(), QStringLiteral("B 1.STY"), fav, 0, QStringLiteral("Ballada 1"));
        KorgUsbTransferDialog dlg([]() { return true; }, []() { return QString(); }, proj.path(), {drive.path()},
                                  sendPrefill(proj.path(), QStringLiteral("A 1.STY"), 12,
                                              QStringLiteral("Acustico 2")));
        dlg.show();
        QTest::qWait(80);
        rb(&dlg, "usbModeMulti")->click();
        QTest::qWait(60);
        QListWidget* list = lst(&dlg, "usbSendRhythmList");
        auto countWhiteInIndicator = [list](int idx) {
            const QImage im = list->viewport()->grab().toImage();
            const QRect r = list->visualItemRect(list->item(idx));
            int n = 0;
            for (int y = r.top(); y <= r.bottom() && y < im.height(); ++y) {
                for (int x = r.left(); x <= r.left() + 18 && x < im.width(); ++x) {
                    if (x < 0 || y < 0) continue;
                    const QColor c = im.pixelColor(x, y);
                    if (c.red() > 225 && c.green() > 225 && c.blue() > 225) ++n;
                }
            }
            return n;
        };
        const int whiteBefore = countWhiteInIndicator(1); // item 1 nao pre-marcado
        for (int i = 0; i < list->count(); ++i) list->item(i)->setCheckState(Qt::Checked);
        QTest::qWait(120);
        const int whiteAfter = countWhiteInIndicator(1);
        check(whiteBefore == 0, "checkbox desmarcado: sem check branco no indicador (item 1)");
        check(whiteAfter > 3, QStringLiteral("checkbox marcado: check branco visivel no indicador (%1 px)")
                                  .arg(whiteAfter));
        const QString p = outDir + QStringLiteral("/com_drive_marcados.png");
        const bool ok = dlg.grab().save(p);
        check(ok && QFileInfo(p).size() > 2000, "print 3 gerado: " + p);
        std::cout << "SHOT " << p.toStdString() << "\n";
    }
}

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    QApplication app(argc, argv);
    prosound::ui::ThemeLoader::applyDarkTheme();
    if (fixturePath().isEmpty()) {
        std::cout << "SKIP: fixture FAVORITE01.STY ausente\n";
        return 0;
    }
    testHomeLockLive();
    testHomeLockPlaying();
    testHomeUnlocked();
    testSendMode1Single();
    testSendDefaultNameFromSlotAndInlineValidation();
    testSendMode2Multi();
    testSendMode3All();
    testSendRulesBlocking();
    testSendOverLimitBlocked();
    testSendConflictAtDestination();
    testSendNewSetAndRejectInvalidNames();
    testReceiveAllBanksFromDrive();
    testReceiveConflictOverwriteMakesBackup();
    testReceiveAbortsWhenDriveMissing();
    testReplaceSlotItemKeepsPositionAndBackup();
    testReplaceAbortsWhenDriveMissing();
    testLiveBlocksReceiveAndReplace();
    testQssSelectorsMatchObjectNames();
    testAwaitingDriveMessage();
    testDriveDetectionExcludesFixedDrives();
    testSendConfirmationShowsDetailsAndCancel();
    testExportSendScreenshots();
    testMenuItemOpensDialog();
    testStyleBrowserButtons();
    std::cout << "KorgUsbUiTests: checks=" << g_checks << " failures=" << g_failures << "\n";
    return g_failures == 0 ? 0 : 1;
}

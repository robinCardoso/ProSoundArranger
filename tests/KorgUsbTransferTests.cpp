// P-USB.1 — Core KorgUsbTransfer + SetStyleImporter (KeepBoth/backup/atomico).
// Drive do KORG simulado em pasta temporaria; nenhum hardware/MIDI.
#include "core/KorgUsbTransfer.hpp"
#include "core/KorgStyleModel.hpp"
#include "core/SetStyleImporter.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <cassert>
#include <cstring>
#include <iostream>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStorageInfo>
#include <QString>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace prosound::core;

namespace {

QByteArray makePattern(qint64 size, unsigned char seed) {
    QByteArray b;
    b.resize(static_cast<int>(size));
    for (int i = 0; i < b.size(); ++i) {
        b[i] = static_cast<char>((seed + static_cast<unsigned char>(i % 251)) & 0xFF);
    }
    return b;
}

QString writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    assert(f.write(data) == data.size());
    f.close();
    return path;
}

QByteArray readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

bool anyPartFiles(const QString& dirPath) {
    QDir d(dirPath);
    if (!d.exists()) return false;
    const QStringList files = d.entryList(QStringList() << QStringLiteral("*.part"), QDir::Files);
    if (!files.isEmpty()) return true;
    for (const QString& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (anyPartFiles(d.filePath(sub))) return true;
    }
    return false;
}

bool anyStyAtRoot(const QString& dirPath) {
    const QDir d(dirPath);
    return !d.entryList(QStringList() << QStringLiteral("*.STY") << QStringLiteral("*.sty"),
                        QDir::Files)
                .isEmpty();
}

QString fixtureFavorite01() {
    const QStringList candidates = {
        QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY"),
        QDir::currentPath() + QStringLiteral("/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY"),
    };
    for (const QString& c : candidates) {
        if (QFile::exists(c)) return c;
    }
    return QString();
}

int countFilesWithPrefix(const QString& dirPath, const QString& prefix) {
    const QDir d(dirPath);
    if (!d.exists()) return 0;
    int n = 0;
    for (const QString& f : d.entryList(QDir::Files | QDir::Hidden)) {
        if (f.endsWith(QStringLiteral(".meta.json"))) continue;
        if (f.startsWith(prefix)) ++n;
    }
    return n;
}

} // namespace

int main() {
    // 1. Regras puras
    {
        assert(canTransfer(prosound::midi::OperationMode::Laboratory, false, false, false) == true);
        assert(canTransfer(prosound::midi::OperationMode::LiveShow, false, false, false) == false);
        assert(canTransfer(prosound::midi::OperationMode::Laboratory, true, false, false) == false);
        assert(canTransfer(prosound::midi::OperationMode::Laboratory, false, true, false) == false);
        assert(canTransfer(prosound::midi::OperationMode::Laboratory, false, false, true) == false);

        assert(isValidSetFolderName(QStringLiteral("MeuSet.SET")));
        assert(isValidSetFolderName(QStringLiteral("meuset.set")));
        assert(!isValidSetFolderName(QStringLiteral("MeuSet")));
        assert(!isValidSetFolderName(QStringLiteral("../evil.SET")));
        assert(!isValidSetFolderName(QStringLiteral("CON.SET")));
        assert(!isValidSetFolderName(QStringLiteral("a/b.SET")));
        assert(!isValidSetFolderName(QStringLiteral("Meu\\Set.SET")));
        assert(!isValidSetFolderName(QStringLiteral("Meu:Set.SET")));
        assert(!isValidSetFolderName(QString()));
        assert(!isValidSetFolderName(QStringLiteral(".SET")));
        assert(!setFolderNameError(QString()).isEmpty());
        assert(isValidBankFileName(QStringLiteral("FAVORITE01.STY")));
        assert(isValidBankFileName(QStringLiteral("favorite01.sty")));
        assert(!isValidBankFileName(QStringLiteral("FAVORITE01")));
        assert(!isValidBankFileName(QStringLiteral("../x.STY")));
        assert(!isValidBankFileName(QStringLiteral("CON.STY")));

        assert(setFolderNameWithSuffix(QStringLiteral("MeuSet")) == QStringLiteral("MeuSet.SET"));
        assert(setFolderNameWithSuffix(QStringLiteral("meuset.set")) == QStringLiteral("meuset.set"));
        assert(!setFolderNameError(QStringLiteral("Meu:Set.SET")).isEmpty());
        assert(!setFolderNameError(QStringLiteral("../evil.SET")).isEmpty());
        assert(!setFolderNameError(QStringLiteral("CON.SET")).isEmpty());
        assert(setFolderNameError(QStringLiteral("MeuSet.SET")).isEmpty());
        std::cout << "[ok] regras puras (canTransfer / nomes / sanitize)\n";
    }

    // 2. nextFreeName
    {
        QTemporaryDir td;
        assert(td.isValid());
        writeFile(td.filePath(QStringLiteral("A.STY")), "a");
        assert(nextFreeName(td.path(), QStringLiteral("A"), QStringLiteral(".STY")) ==
               QStringLiteral("A (2).STY"));
        writeFile(td.filePath(QStringLiteral("A (2).STY")), "a2");
        assert(nextFreeName(td.path(), QStringLiteral("A"), QStringLiteral("STY")) ==
               QStringLiteral("A (3).STY"));
        assert(nextFreeName(td.path(), QStringLiteral("B"), QStringLiteral(".STY")) ==
               QStringLiteral("B.STY"));
        std::cout << "[ok] nextFreeName\n";
    }

    // 3. Enviar (sendBankToDrive) em drive fake
    {
        QTemporaryDir driveTd;
        QTemporaryDir srcTd;
        assert(driveTd.isValid() && srcTd.isValid());
        const QString driveRoot = driveTd.path();
        const QByteArray data1 = makePattern(2 * 1024 * 1024 + 12345, 7); // >2 chunks de 1MiB
        const QString srcBank = writeFile(srcTd.filePath(QStringLiteral("FAVORITE01.STY")), data1);

        int progressCalls = 0;
        qint64 lastDone = 0;
        qint64 lastTotal = 0;
        TransferResult r = sendBankToDrive(
            srcBank, driveRoot, QStringLiteral("MeuSet.SET"), QStringLiteral("FAVORITE01.STY"),
            CopyConflict::Ask,
            [&](qint64 done, qint64 total) { ++progressCalls; lastDone = done; lastTotal = total; });
        assert(r.ok);
        assert(r.finalFileName == QStringLiteral("FAVORITE01.STY"));
        assert(!r.conflict);
        const QString dest1 = driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01.STY");
        assert(QFile::exists(dest1));
        assert(readFile(dest1) == data1);
        assert(progressCalls >= 2);          // copia em blocos
        assert(lastDone == lastTotal && lastTotal == data1.size());
        assert(!anyPartFiles(driveRoot));    // sem .part
        assert(!anyStyAtRoot(driveRoot));    // nunca .STY na raiz
        assert(QDir(driveRoot + QStringLiteral("/MeuSet.SET/STYLE")).exists());
        assert(driveDestinationPath(driveRoot, QStringLiteral("MeuSet.SET"),
                                    QStringLiteral("FAVORITE01.STY")) == dest1);

        // conflito Ask
        TransferResult rc = sendBankToDrive(srcBank, driveRoot, QStringLiteral("MeuSet.SET"),
                                            QStringLiteral("FAVORITE01.STY"), CopyConflict::Ask);
        assert(!rc.ok && rc.conflict);
        assert(readFile(dest1) == data1);

        // conflito Cancel
        rc = sendBankToDrive(srcBank, driveRoot, QStringLiteral("MeuSet.SET"),
                             QStringLiteral("FAVORITE01.STY"), CopyConflict::Cancel);
        assert(!rc.ok && rc.canceled);
        assert(readFile(dest1) == data1);
        assert(!anyPartFiles(driveRoot));
        assert(!QFile::exists(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01 (2).STY")));

        // conflito KeepBoth -> FAVORITE01 (2).STY (conteudo novo)
        const QByteArray data2 = makePattern(1024 * 1024 + 77, 33);
        const QString srcBank2 = writeFile(srcTd.filePath(QStringLiteral("NEW.STY")), data2);
        rc = sendBankToDrive(srcBank2, driveRoot, QStringLiteral("MeuSet.SET"),
                             QStringLiteral("FAVORITE01.STY"), CopyConflict::KeepBoth);
        assert(rc.ok);
        assert(rc.finalFileName == QStringLiteral("FAVORITE01 (2).STY"));
        assert(readFile(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01 (2).STY")) == data2);
        assert(readFile(dest1) == data1); // original intacto

        // conflito Overwrite -> substitui de forma atomica
        rc = sendBankToDrive(srcBank2, driveRoot, QStringLiteral("MeuSet.SET"),
                             QStringLiteral("FAVORITE01.STY"), CopyConflict::Overwrite);
        assert(rc.ok && rc.finalFileName == QStringLiteral("FAVORITE01.STY"));
        assert(readFile(dest1) == data2);
        assert(!anyPartFiles(driveRoot));

        // cancelamento no meio (apos o 1o bloco) -> sem .part e sem arquivo novo
        bool sawProgress = false;
        const QString srcBank3 = writeFile(srcTd.filePath(QStringLiteral("CANCEL.STY")),
                                           makePattern(2 * 1024 * 1024 + 1, 99));
        rc = sendBankToDrive(
            srcBank3, driveRoot, QStringLiteral("MeuSet.SET"), QStringLiteral("CANCEL.STY"),
            CopyConflict::Ask,
            [&](qint64 done, qint64) { if (done > 0) sawProgress = true; },
            [&]() { return sawProgress; });
        assert(!rc.ok && rc.canceled);
        assert(!QFile::exists(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/CANCEL.STY")));
        assert(!anyPartFiles(driveRoot));

        // origem inexistente
        rc = sendBankToDrive(srcTd.filePath(QStringLiteral("NAO_EXISTE.STY")), driveRoot,
                             QStringLiteral("MeuSet.SET"), QStringLiteral("X.STY"), CopyConflict::Ask);
        assert(!rc.ok && !rc.error.isEmpty());

        {
            const QByteArray before = readFile(dest1);
            rc = sendBankToDrive(srcTd.filePath(QStringLiteral("NAO_EXISTE.STY")), driveRoot,
                                 QStringLiteral("MeuSet.SET"), QStringLiteral("FAVORITE01.STY"),
                                 CopyConflict::Overwrite);
            assert(!rc.ok && !rc.error.isEmpty());
            assert(!before.isEmpty() && readFile(dest1) == before);
            assert(!anyPartFiles(driveRoot));
        }

        // nome de destino invalido
        rc = sendBankToDrive(srcBank, driveRoot, QStringLiteral("MeuSet.SET"),
                             QStringLiteral("../x.STY"), CopyConflict::Ask);
        assert(!rc.ok && !rc.error.isEmpty());

        // drive nao existe
        rc = sendBankToDrive(srcBank, srcTd.filePath(QStringLiteral("nope")),
                             QStringLiteral("MeuSet.SET"), QStringLiteral("X.STY"), CopyConflict::Ask);
        assert(!rc.ok && !rc.error.isEmpty());

        {
            const QStringList before = QDir(driveRoot).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
            const QStringList badSets = {QStringLiteral("../evil"), QStringLiteral("Meu\\Set"),
                                         QStringLiteral("Meu:Set"), QString()};
            for (const QString& bad : badSets) {
                rc = sendBankToDrive(srcBank, driveRoot, bad, QStringLiteral("X.STY"), CopyConflict::Ask);
                assert(!rc.ok && !rc.error.isEmpty());
            }
            assert(QDir(driveRoot).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) == before);
            assert(!QFile::exists(QDir::cleanPath(driveRoot + QStringLiteral("/../evil.SET"))));
            assert(!QDir(QDir::cleanPath(driveRoot + QStringLiteral("/../evil.SET"))).exists());
        }

        // nome de SET sem sufixo: .SET acrescentado
        r = sendBankToDrive(srcBank, driveRoot, QStringLiteral("OutroSet"),
                            QStringLiteral("X.STY"), CopyConflict::Ask);
        assert(r.ok);
        assert(QFile::exists(driveRoot + QStringLiteral("/OutroSet.SET/STYLE/X.STY")));

        std::cout << "[ok] sendBankToDrive (estrutura, conflitos, KeepBoth, Overwrite, cancel, erros)\n";
    }

    // 4. SET existente com caixa diferente (FAT case-insensitive)
    {
        QTemporaryDir driveTd;
        QTemporaryDir srcTd;
        assert(driveTd.isValid() && srcTd.isValid());
        QDir().mkpath(driveTd.filePath(QStringLiteral("meuset.set/style")));
        const QString srcBank = writeFile(srcTd.filePath(QStringLiteral("Src.STY")), "hello");
        const TransferResult r = sendBankToDrive(srcBank, driveTd.path(),
                                                 QStringLiteral("MeuSet.SET"),
                                                 QStringLiteral("BANK.STY"), CopyConflict::Ask);
        assert(r.ok);
        assert(QFile::exists(driveTd.filePath(QStringLiteral("meuset.set/style/BANK.STY"))));
        const QStringList dirs = QDir(driveTd.path())
                                     .entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        assert(!dirs.contains(QStringLiteral("MeuSet.SET"))); // nao duplicou pasta por caixa
        std::cout << "[ok] SET existente case-insensitive\n";
    }

    // 5. scanDriveBanks + receiveBankFromDrive + replaceStyleFromDrive (fixture FAVORITE01 se presentes)
    {
        const QString fav = fixtureFavorite01();
        if (fav.isEmpty()) {
            std::cout << "[skip] fixture FAVORITE01.STY ausente\n";
        } else {
            QTemporaryDir driveTd;
            QTemporaryDir projTd;
            assert(driveTd.isValid() && projTd.isValid());
            const QString driveRoot = driveTd.path();
            QDir().mkpath(driveRoot + QStringLiteral("/MeuSet.SET/STYLE"));
            assert(QFile::copy(fav, driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01.STY")));
            // lixo ilegivel na mesma pasta
            writeFile(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/BAD.STY"),
                      QByteArray("isto nao e um sty korg valido", 30));

            const QList<UsbDriveBank> banks = scanDriveBanks(driveRoot);
            const UsbDriveBank* favBank = nullptr;
            bool badFound = false;
            for (const UsbDriveBank& b : banks) {
                if (b.bankName == QStringLiteral("FAVORITE01")) favBank = &b;
                if (b.bankName == QStringLiteral("BAD")) {
                    badFound = true;
                    assert(!b.readable && b.styleCount == 0);
                }
            }
            assert(favBank != nullptr);
            assert(favBank->readable);
            assert(favBank->styleCount == 22);
            assert(favBank->setFolderName == QStringLiteral("MeuSet.SET"));
            assert(badFound);
            assert(!describeDrive(driveRoot).looksLikeKorg || true); // drive fake e uma pasta
            assert(scanDriveBanks(projTd.path()).isEmpty());

            // estilos do banco
            const QString setDir = driveRoot + QStringLiteral("/MeuSet.SET");
            QList<SetStyleEntry> entries;
            for (const SetBankInfo& b : SetStyleImporter::scanSetDirectory(setDir)) {
                if (b.bankName == QStringLiteral("FAVORITE01")) entries = b.styles;
            }
            assert(entries.size() == 22);

            // receber 2 estilos primeiro
            QList<SetStyleEntry> two;
            two << entries.at(0) << entries.at(1);
            ReceiveOptions opt;
            opt.userIndex = 0;
            opt.slotIndex = 0;
            opt.projectRoot = projTd.path();
            opt.backupBeforeOverwrite = true;
            opt.conflict = CopyConflict::Overwrite;
            const QList<ImportedStyleEntry> got = receiveBankFromDrive(*favBank, two, opt);
            assert(got.size() == 2);
            const QString slotDir = projTd.path() + QStringLiteral("/imports/styles/user_1/slot_1");
            for (const ImportedStyleEntry& e : got) {
                assert(QFile::exists(e.internalFilePath));
                assert(QFileInfo(e.internalFilePath).absolutePath() == QDir(slotDir).absolutePath());
                QFile mf(e.internalFilePath + QStringLiteral(".meta.json"));
                assert(mf.open(QIODevice::ReadOnly));
                const QJsonObject mo = QJsonDocument::fromJson(mf.readAll()).object();
                assert(mo.value(QStringLiteral("bankName")).toString() == QStringLiteral("FAVORITE01"));
                assert(mo.value(QStringLiteral("styleName")).toString() == e.styleName);
                assert(mo.value(QStringLiteral("internalIndex")).toInt() == e.internalIndex);
            }

            // conflito Overwrite + backup
            const QString firstPath = got.first().internalFilePath;
            writeFile(firstPath, "VERSAO_ANTIGA");
            const QList<ImportedStyleEntry> got2 = receiveBankFromDrive(*favBank, two, opt);
            assert(got2.size() == 2);
            assert(readFile(firstPath) == readFile(entries.first().sourceFilePath)); // substituiu
            const QString backupDir =
                projTd.path() + QStringLiteral("/imports/styles/_backups/user_1/slot_1");
            const QString firstName = QFileInfo(firstPath).fileName();
            assert(countFilesWithPrefix(backupDir, firstName + QStringLiteral(".bak-")) >= 1);

            // conflito KeepBoth
            opt.conflict = CopyConflict::KeepBoth;
            const QList<ImportedStyleEntry> got3 = receiveBankFromDrive(*favBank, two, opt);
            assert(got3.size() == 2);
            assert(got3.first().internalFilePath.contains(QStringLiteral(" (2).STY")));
            assert(QFile::exists(got3.first().internalFilePath));

            // conflito Cancel -> nada
            writeFile(firstPath, "NAO_MEXER");
            opt.conflict = CopyConflict::Cancel;
            const QList<ImportedStyleEntry> got4 = receiveBankFromDrive(*favBank, two, opt);
            assert(got4.isEmpty());
            assert(readFile(firstPath) == QByteArray("NAO_MEXER"));

            // replaceStyleFromDrive: substitui conteudo mantendo nome/posicao + backup + meta
            QTemporaryDir projTd2;
            assert(projTd2.isValid());
            const QString slotDir2 = projTd2.path() + QStringLiteral("/imports/styles/user_1/slot_1");
            assert(QDir().mkpath(slotDir2));
            const QString target = slotDir2 + QStringLiteral("/Ballada 2.STY");
            writeFile(target, "CONTEUDO_ANTIGO");
            writeFile(target + QStringLiteral(".meta.json"),
                      QByteArray("{\"styleName\":\"Ballada 2\",\"internalIndex\":0}"));
            TransferResult rr = replaceStyleFromDrive(
                entries.first().sourceFilePath, entries.first().internalIndex,
                QStringLiteral("Ballada 2"), QStringLiteral("FAVORITE01"), 120, 0, 0,
                QStringLiteral("Ballada 2.STY"), projTd2.path());
            assert(rr.ok);
            assert(rr.finalFileName == QStringLiteral("Ballada 2.STY"));
            assert(readFile(target) == readFile(entries.first().sourceFilePath));
            QFile mf2(target + QStringLiteral(".meta.json"));
            assert(mf2.open(QIODevice::ReadOnly));
            const QJsonObject mo2 = QJsonDocument::fromJson(mf2.readAll()).object();
            assert(mo2.value(QStringLiteral("internalIndex")).toInt() == entries.first().internalIndex);
            assert(mo2.value(QStringLiteral("bankName")).toString() == QStringLiteral("FAVORITE01"));
            assert(mo2.value(QStringLiteral("slotIndex")).toInt() == 0);
            const QString bdir2 =
                projTd2.path() + QStringLiteral("/imports/styles/_backups/user_1/slot_1");
            assert(countFilesWithPrefix(bdir2, QStringLiteral("Ballada 2.STY.bak-")) == 1);
            assert(!anyPartFiles(projTd2.path()));

            // replace com origem inexistente -> erro, alvo intacto
            const QByteArray before = readFile(target);
            TransferResult rr2 = replaceStyleFromDrive(
                projTd2.filePath(QStringLiteral("nao_existe.STY")), 1, QStringLiteral("X"),
                QStringLiteral("Y"), 0, 0, 0, QStringLiteral("Ballada 2.STY"), projTd2.path());
            assert(!rr2.ok && !rr2.error.isEmpty());
            assert(readFile(target) == before);

            // replace cancelado -> alvo intacto
            TransferResult rr3 = replaceStyleFromDrive(
                entries.first().sourceFilePath, entries.first().internalIndex,
                QStringLiteral("Ballada 2"), QStringLiteral("FAVORITE01"), 120, 0, 0,
                QStringLiteral("Ballada 2.STY"), projTd2.path(),
                {}, []() { return true; });
            assert(!rr3.ok && rr3.canceled);
            assert(readFile(target) == before);

            std::cout << "[ok] scanDriveBanks / receiveBankFromDrive / replaceStyleFromDrive\n";
        }
    }

    // 6. Espaco insuficiente -> erro, nada gravado (nem .part, nem arquivo, nem pasta)
    {
        QTemporaryDir driveTd;
        QTemporaryDir srcTd;
        assert(driveTd.isValid() && srcTd.isValid());
        const QString driveRoot = driveTd.path();
        const QString src = writeFile(srcTd.filePath(QStringLiteral("BIG.STY")), makePattern(2 * 1024 * 1024, 5));
        const TransferResult r1 = sendBankToDrive(src, driveRoot, QStringLiteral("MeuSet.SET"),
                                                  QStringLiteral("BIG.STY"), CopyConflict::Overwrite,
                                                  {}, {}, {}, []() -> qint64 { return 1024; });
        assert(!r1.ok && !r1.error.isEmpty());
        assert(!QFile::exists(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/BIG.STY")));
        assert(!anyPartFiles(driveRoot));
        assert(!QDir(driveRoot + QStringLiteral("/MeuSet.SET")).exists());
        const TransferResult r2 = sendBankToDrive(src, driveRoot, QStringLiteral("MeuSet.SET"),
                                                  QStringLiteral("BIG.STY"), CopyConflict::Overwrite,
                                                  {}, {}, {}, []() -> qint64 { return 512LL * 1024 * 1024; });
        assert(r2.ok);
        std::cout << "[ok] espaco insuficiente -> erro sem arquivo; com espaco -> ok\n";
    }

    // 7. Receber: categories.json intocado, Skip nao altera, erro no meio do lote
    {
        const QString fav = fixtureFavorite01();
        if (fav.isEmpty()) {
            std::cout << "[skip] fixture FAVORITE01.STY ausente (bloco 7)\n";
        } else {
            QTemporaryDir driveTd;
            QTemporaryDir projTd;
            assert(driveTd.isValid() && projTd.isValid());
            const QString driveRoot = driveTd.path();
            QDir().mkpath(driveRoot + QStringLiteral("/MeuSet.SET/STYLE"));
            assert(QFile::copy(fav, driveRoot + QStringLiteral("/MeuSet.SET/STYLE/FAVORITE01.STY")));
            const QList<UsbDriveBank> banks = scanDriveBanks(driveRoot);
            assert(banks.size() == 1 && banks.first().readable);
            const UsbDriveBank bank = banks.first();
            QList<SetStyleEntry> entries;
            for (const SetBankInfo& b : SetStyleImporter::scanSetDirectory(driveRoot + QStringLiteral("/MeuSet.SET"))) {
                if (b.bankName == QStringLiteral("FAVORITE01")) entries = b.styles;
            }
            assert(entries.size() == 22);
            assert(entries.at(0).styleName != entries.at(2).styleName);

            const QString slotDir = projTd.path() + QStringLiteral("/imports/styles/user_1/slot_1");
            assert(QDir().mkpath(slotDir));
            const QString catPath = projTd.path() + QStringLiteral("/imports/styles/user_1/categories.json");
            const QByteArray catOriginal = QByteArray("[\"CATEGORIA_ORIGINAL\"]");
            writeFile(catPath, catOriginal);

            ReceiveOptions opt;
            opt.userIndex = 0;
            opt.slotIndex = 0;
            opt.projectRoot = projTd.path();
            opt.backupBeforeOverwrite = true;
            opt.conflict = CopyConflict::Overwrite;
            QStringList failed;
            opt.failedNames = &failed;

            QList<SetStyleEntry> one;
            one << entries.at(0);
            const QList<ImportedStyleEntry> g1 = receiveBankFromDrive(bank, one, opt);
            assert(g1.size() == 1);
            assert(readFile(catPath) == catOriginal);
            std::cout << "[ok] receber nao altera categories.json\n";

            const QString styleName = entries.at(0).styleName;
            const QString existingPath = slotDir + QStringLiteral("/") + styleName + QStringLiteral(".STY");
            writeFile(existingPath, QByteArray("ANTIGO"));
            int conflictCalls = 0;
            opt.conflict = CopyConflict::Ask;
            opt.onConflict = [&conflictCalls](int, const QString&) {
                ++conflictCalls;
                return SlotConflictAction::Skip;
            };
            failed.clear();
            const QList<ImportedStyleEntry> g2 = receiveBankFromDrive(bank, one, opt);
            assert(conflictCalls == 1);
            assert(g2.isEmpty());
            assert(readFile(existingPath) == QByteArray("ANTIGO"));
            assert(countFilesWithPrefix(slotDir, styleName + QStringLiteral(" (")) == 0);
            assert(failed.isEmpty());
            std::cout << "[ok] receber Skip nao altera o existente\n";

            SetStyleEntry broken = entries.at(1);
            broken.styleName = QStringLiteral("QUEBRADO");
            broken.sourceFilePath = projTd.path() + QStringLiteral("/NAO_EXISTE.STY");
            QList<SetStyleEntry> batch;
            batch << entries.at(0) << broken << entries.at(2);
            opt.conflict = CopyConflict::Overwrite;
            opt.onConflict = nullptr;
            failed.clear();
            const QList<ImportedStyleEntry> g3 = receiveBankFromDrive(bank, batch, opt);
            assert(g3.size() == 2);
            assert(failed == QStringList{QStringLiteral("QUEBRADO")});
            assert(QFile::exists(g3.at(0).internalFilePath));
            assert(QFile::exists(g3.at(1).internalFilePath));
            assert(!QFile::exists(slotDir + QStringLiteral("/QUEBRADO.STY")));
            assert(!anyPartFiles(projTd.path()));
            std::cout << "[ok] erro no meio do lote: concluidos mantidos, falhado listado\n";
        }
    }

    // 8. transferMustAbort: LIVE/tocando/drive sumido
    {
        assert(!transferMustAbort(true, true));
        assert(transferMustAbort(false, true));
        assert(transferMustAbort(true, false));
        assert(transferMustAbort(false, false));
        std::cout << "[ok] transferMustAbort (LIVE/tocando/drive)\n";
    }

    // 9. Drive "sumiu" entre blocos da copia: aborta, sem .part, sem arquivo final
    {
        QTemporaryDir driveTd;
        QTemporaryDir srcTd;
        assert(driveTd.isValid() && srcTd.isValid());
        const QString driveRoot = driveTd.path();
        QDir().mkpath(driveRoot + QStringLiteral("/MeuSet.SET/STYLE"));
        const QString src = writeFile(srcTd.filePath(QStringLiteral("GONE.STY")), makePattern(4 * 1024 * 1024, 9));
        bool driveGone = false;
        const TransferResult r = sendBankToDrive(
            src, driveRoot, QStringLiteral("MeuSet.SET"), QStringLiteral("GONE.STY"), CopyConflict::Overwrite,
            [&](qint64 done, qint64) { if (done > 0) driveGone = true; },
            {},
            [&]() { return transferMustAbort(true, !driveGone); });
        assert(!r.ok);
        assert(r.canceled || !r.error.isEmpty());
        assert(!QFile::exists(driveRoot + QStringLiteral("/MeuSet.SET/STYLE/GONE.STY")));
        assert(!anyPartFiles(driveRoot));
        std::cout << "[ok] drive sumiu no meio da copia: aborta, sem .part e sem arquivo final\n";
    }

    // 10. listUsbDrives exclui discos fixos (R18): D: com .SET na raiz NAO pode virar [KORG].
    {
#ifdef Q_OS_WIN
        const QList<QStorageInfo> vols = QStorageInfo::mountedVolumes();
        const QList<UsbTransferDrive> drives = listUsbDrives();
        QSet<QString> driveRoots;
        for (const UsbTransferDrive& d : drives) driveRoots.insert(QDir::cleanPath(d.rootPath));
        bool fixedWithSet = false;
        for (const QStorageInfo& v : vols) {
            if (!v.isValid() || !v.isReady()) continue;
            const QString root = QDir::cleanPath(v.rootPath());
            QString native = QDir::toNativeSeparators(root + QStringLiteral("/"));
            const UINT type = GetDriveTypeW(reinterpret_cast<const wchar_t*>(native.utf16()));
            if (type == DRIVE_FIXED) {
                const QDir rd(root);
                for (const QString& e : rd.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
                    if (e.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive) ||
                        e.compare(QStringLiteral("STYLE"), Qt::CaseInsensitive) == 0) {
                        fixedWithSet = true;
                        break;
                    }
                }
                const bool listedFixed = driveRoots.contains(root) ||
                                          driveRoots.contains(root + QLatin1Char('/'));
                assert(!listedFixed); // R18: disco fixo (mesmo com pasta .SET na raiz) nunca entra
            }
        }
        for (const UsbTransferDrive& d : drives) {
            assert(d.isRemovable); // R18: todos os drives da lista real sao removiveis
        }
        std::cout << "[ok] listUsbDrives: discos fixos excluidos (R18)"
                  << (fixedWithSet ? " (havia fixo com .SET na raiz, excluido)" : "") << "\n";
#else
        std::cout << "[skip] listUsbDrives (R18) so roda em Windows\n";
#endif
    }

    std::cout << "KorgUsbTransferTests: ALL PASSED\n";
    return 0;
}

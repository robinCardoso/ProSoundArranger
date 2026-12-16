#include "core/SetStyleImporter.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>

using namespace prosound::core;

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tempSet;
    assert(tempSet.isValid());
    const QString setPath = tempSet.filePath(QStringLiteral("MeuSet.SET"));
    const QString styleSubdir = setPath + QStringLiteral("/STYLE");
    QDir().mkpath(styleSubdir);

    {
        QFile f1(styleSubdir + QStringLiteral("/Sertanejo.STY"));
        const bool ok1 = f1.open(QIODevice::WriteOnly);
        assert(ok1);
        f1.write("STY_DUMMY_1");
    }
    {
        QFile f2(styleSubdir + QStringLiteral("/Forro.STY"));
        const bool ok2 = f2.open(QIODevice::WriteOnly);
        assert(ok2);
        f2.write("STY_DUMMY_2");
    }

    {
        QFile f3(styleSubdir + QStringLiteral("/Bossa.STY"));
        const bool ok3 = f3.open(QIODevice::WriteOnly);
        assert(ok3);
        f3.write("STY_DUMMY_3");
    }

    // Pasta inexistente retorna vazio sem crash
    assert(SetStyleImporter::scanSetDirectory(QStringLiteral("C:/nao_existe_12345.SET")).isEmpty());

    const auto banks = SetStyleImporter::scanSetDirectory(setPath);
    assert(banks.size() == 3);

    QTemporaryDir projectDir;
    assert(projectDir.isValid());
    const QList<SetStyleEntry> threeStyles = {
        banks[0].styles[0], banks[1].styles[0], banks[2].styles[0]
    };
    const auto imported = SetStyleImporter::importSelectedStyles(
        threeStyles, 0, projectDir.path(), 0);
    assert(imported.size() == 3);
    assert(imported[0].slotIndex == 0 && imported[0].internalFilePath.contains(QStringLiteral("slot_1/")));
    assert(imported[1].slotIndex == 0 && imported[1].internalFilePath.contains(QStringLiteral("slot_1/")));
    assert(imported[2].slotIndex == 0 && imported[2].internalFilePath.contains(QStringLiteral("slot_1/")));
    assert(imported[0].trustStatus == prosound::midi::MappingTrustStatus::Draft);
    assert(QFile::exists(imported[0].internalFilePath));
    assert(QFile::exists(imported[1].internalFilePath));
    assert(QFile::exists(imported[2].internalFilePath));

    // Categorias: salvar e carregar nome do Slot 1
    assert(SetStyleImporter::saveCategoryName(0, 0, QStringLiteral("SERTANEJO"), projectDir.path()));
    const QStringList cats = SetStyleImporter::loadCategoryNames(0, projectDir.path());
    assert(cats.size() == 16 && cats[0] == QStringLiteral("SERTANEJO") && cats[1] == QStringLiteral("Slot 2"));

    // Conflito no Slot 1 com Skip não sobrescreve
    bool conflictCalled = false;
    const auto skipped = SetStyleImporter::importSelectedStyles(
        {banks[0].styles[0]}, 0, projectDir.path(), 0,
        [&](int slotIdx, const QString&) {
            conflictCalled = (slotIdx == 0);
            return SlotConflictAction::Skip;
        });
    assert(conflictCalled);
    assert(skipped.isEmpty());

    // Promoção Draft -> Verified bloqueada em LiveShow, liberada em Laboratory, e demote Verified -> Draft
    assert(!SetStyleImporter::promoteStyleToVerified(
        imported[0].internalFilePath, prosound::midi::OperationMode::LiveShow));
    assert(!QFile::exists(imported[0].internalFilePath + QStringLiteral(".verified")));

    assert(SetStyleImporter::promoteStyleToVerified(
        imported[0].internalFilePath, prosound::midi::OperationMode::Laboratory));
    assert(QFile::exists(imported[0].internalFilePath + QStringLiteral(".verified")));

    assert(SetStyleImporter::demoteStyleToDraft(imported[0].internalFilePath));
    assert(!QFile::exists(imported[0].internalFilePath + QStringLiteral(".verified")));

    // Apagar a pasta .SET original não quebra o arquivo copiado
    QDir(setPath).removeRecursively();
    assert(QFile::exists(imported[0].internalFilePath));

    std::cout << "SetStyleImporterTests: ALL PASSED\n";
    return 0;
}

import QtQuick.Dialogs

FolderDialog {
    title: qsTr("Choose a Klicky pack folder")
    options: FolderDialog.DontResolveSymlinks
    onAccepted: packImport.check(selectedFolder)
}

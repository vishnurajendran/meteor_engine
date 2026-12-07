//
// table_editor_window.h
//
// Window/Table Editor: edits an MTableDataAsset (.csv) as a spreadsheet.
// Double-clicking a .csv in the Assets window opens it here.
//
//   - Cells edit in place. Edits go straight to the asset (marked dirty, so
//     play mode sees them); Save writes the file, Revert reloads it.
//   - Right-click a column header to rename, insert, move or delete it;
//     right-click a row number for the same on rows (and Duplicate).
//   - The first column is the row key (getValueByKey): it stays in view when
//     scrolling, and empty or repeated keys and column names are flagged.
//   - Undo / Redo are the window's own buttons: the editor's Ctrl+Z / Ctrl+Y
//     undo scene edits and fire whichever window has focus.
//

#pragma once
#ifndef METEOR_ENGINE_TABLE_EDITOR_WINDOW_H
#define METEOR_ENGINE_TABLE_EDITOR_WINDOW_H

#include <string>
#include <vector>

#include "core/engine/assetmanagement/asset/asset_handle.h"
#include "core/engine/data/data_assets/table_data_asset.h"
#include "editor/window/imgui/imguisubwindow.h"

class MTableEditorWindow : public MImGuiSubWindow
{
    DEFINE_OBJECT_SUBCLASS(MTableEditorWindow)

public:
    MTableEditorWindow();
    explicit MTableEditorWindow(int x, int y);

    // Opens (and focuses) the editor on `table`.
    static void openTable(MTableDataAsset* table);

    void setTable(MTableDataAsset* table);
    void onGui(float deltaTime) override;

private:
    struct SSnapshot
    {
        std::vector<SString>              columns;
        std::vector<std::vector<SString>> rows;
    };

    static constexpr size_t MAX_UNDO = 128;

    MTableDataAsset* resolve() const { return table.get(); }

    // Call before every change: saves the table for Undo, clears Redo.
    void pushUndo(const MTableDataAsset& asset);
    void pushUndo(SSnapshot snapshot);
    void undo(MTableDataAsset& asset);
    void redo(MTableDataAsset& asset);
    static SSnapshot capture(const MTableDataAsset& asset);

    void drawToolbar(MTableDataAsset& asset);
    void drawTable(MTableDataAsset& asset);
    void drawColumnHeader(MTableDataAsset& asset, int column);
    void drawRowHeader(MTableDataAsset& asset, int row);
    void drawEmptyState(MTableDataAsset& asset);
    void refreshTitle(const MTableDataAsset* asset);

    // Rows matching the filter (all rows when it is empty), rebuilt each frame.
    void buildVisibleRows(const MTableDataAsset& asset);

    TAssetHandle<MTableDataAsset> table;

    std::vector<SSnapshot> undoStack;
    std::vector<SSnapshot> redoStack;
    SSnapshot              editStart;          // the table when the active cell started editing
    bool                   cellEditOpen = false;

    std::string      filter;
    std::vector<int> visibleRows;

    // Column header popup
    int         renameColumn = -1;
    std::string renameBuffer;
    bool        focusRename = false;

    // Deferred structural edits (applied after the table is drawn).
    enum class EPendingOp { None, InsertRow, DuplicateRow, RemoveRow, MoveRow,
                            InsertColumn, RemoveColumn, MoveColumn, RenameColumn };
    EPendingOp  pendingOp = EPendingOp::None;
    int         pendingA = 0;
    int         pendingB = 0;
    std::string pendingText;
    void requestOp(EPendingOp op, int a, int b = 0, const std::string& text = {});
    void applyPendingOp(MTableDataAsset& asset);
};

#endif // METEOR_ENGINE_TABLE_EDITOR_WINDOW_H

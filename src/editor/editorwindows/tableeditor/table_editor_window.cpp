//
// table_editor_window.cpp
//

#include "table_editor_window.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <unordered_map>

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include "core/engine/assetmanagement/assetmanager/asset_manager_subsystem.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/utils/fileio.h"
#include "core/utils/logger.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"

EDITOR_REGISTER_SUBWINDOW("Table Editor", "Window/Table Editor", MTableEditorWindow)

namespace
{
    const ImVec4 WARNING_TEXT(1.0f, 0.75f, 0.3f, 1.0f);
    const ImU32  WARNING_CELL = IM_COL32(200, 70, 50, 70);

    bool containsNoCase(const std::string& haystack, const std::string& needle)
    {
        if (needle.empty())
            return true;
        const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                                    [](char a, char b) {
                                        return std::tolower(static_cast<unsigned char>(a))
                                            == std::tolower(static_cast<unsigned char>(b));
                                    });
        return it != haystack.end();
    }

    // "Column 3", "Column 3_1", ... - a name not used yet.
    SString uniqueColumnName(const std::vector<SString>& columns, int number)
    {
        const SString base = SString::format("Column {0}", SString::fromInt(number));
        SString name = base;
        for (int i = 1; std::find(columns.begin(), columns.end(), name) != columns.end(); ++i)
            name = base + "_" + SString::fromInt(i);
        return name;
    }
}

MTableEditorWindow::MTableEditorWindow() : MTableEditorWindow(760, 480) {}

MTableEditorWindow::MTableEditorWindow(int x, int y) : MImGuiSubWindow(x, y)
{
    title = "Table Editor";
}

void MTableEditorWindow::openTable(MTableDataAsset* asset)
{
    auto* window = MEditorSubWindowRegistry::get<MTableEditorWindow>();
    if (!window)
    {
        MERROR("Table Editor: the window is not registered");
        return;
    }
    window->setTable(asset);
    window->setOpen(true);
    window->focusNext = true;   // also when it was already open
}

void MTableEditorWindow::setTable(MTableDataAsset* asset)
{
    if (asset == resolve())
        return;
    // A handle resolves by GUID each frame, so a reload or a move keeps working
    // and a deleted table just shows the empty state.
    auto* assets = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();
    table = asset && assets ? assets->getAsset<MTableDataAsset>(asset->getPath())
                            : TAssetHandle<MTableDataAsset>();
    undoStack.clear();
    redoStack.clear();
    cellEditOpen = false;
    filter.clear();
    renameColumn = -1;
    pendingOp    = EPendingOp::None;
    refreshTitle(asset);
}

// -- Undo -----------------------------------------------------------------------------

MTableEditorWindow::SSnapshot MTableEditorWindow::capture(const MTableDataAsset& asset)
{
    return { asset.getColumnNamesRef(), asset.getRowsRef() };
}

void MTableEditorWindow::pushUndo(const MTableDataAsset& asset)
{
    pushUndo(capture(asset));
}

void MTableEditorWindow::pushUndo(SSnapshot snapshot)
{
    undoStack.push_back(std::move(snapshot));
    if (undoStack.size() > MAX_UNDO)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
}

void MTableEditorWindow::undo(MTableDataAsset& asset)
{
    if (undoStack.empty())
        return;
    redoStack.push_back(capture(asset));
    SSnapshot s = std::move(undoStack.back());
    undoStack.pop_back();
    asset.setTable(std::move(s.columns), std::move(s.rows));
}

void MTableEditorWindow::redo(MTableDataAsset& asset)
{
    if (redoStack.empty())
        return;
    undoStack.push_back(capture(asset));
    SSnapshot s = std::move(redoStack.back());
    redoStack.pop_back();
    asset.setTable(std::move(s.columns), std::move(s.rows));
}

// -- Structural edits -----------------------------------------------------------------
// Requested from popups while the table is drawn, applied once it has ended,
// so indices never change in the middle of a frame.

void MTableEditorWindow::requestOp(EPendingOp op, int a, int b, const std::string& text)
{
    pendingOp   = op;
    pendingA    = a;
    pendingB    = b;
    pendingText = text;
}

void MTableEditorWindow::applyPendingOp(MTableDataAsset& asset)
{
    const EPendingOp op = pendingOp;
    pendingOp = EPendingOp::None;
    if (op == EPendingOp::None)
        return;

    SSnapshot before = capture(asset);
    bool changed = false;
    switch (op)
    {
        case EPendingOp::InsertRow:    changed = asset.insertRow(pendingA); break;
        case EPendingOp::RemoveRow:    changed = asset.removeRow(pendingA); break;
        case EPendingOp::MoveRow:      changed = asset.moveRow(pendingA, pendingB); break;
        case EPendingOp::DuplicateRow:
        {
            if (pendingA < 0 || pendingA >= asset.getRowCount())
                break;
            auto rows = asset.getRowsRef();
            rows.insert(rows.begin() + pendingA + 1, rows[pendingA]);
            changed = asset.setTable(asset.getColumnNamesRef(), std::move(rows));
            break;
        }
        case EPendingOp::InsertColumn:
            changed = asset.insertColumn(pendingA, uniqueColumnName(asset.getColumnNamesRef(), asset.getColumnCount() + 1));
            break;
        case EPendingOp::RemoveColumn: changed = asset.removeColumn(pendingA); break;
        case EPendingOp::MoveColumn:   changed = asset.moveColumn(pendingA, pendingB); break;
        case EPendingOp::RenameColumn: changed = asset.renameColumn(pendingA, SString(pendingText)); break;
        default: break;
    }

    if (changed && (before.columns != asset.getColumnNamesRef() || before.rows != asset.getRowsRef()))
        pushUndo(std::move(before));
}

// -- Drawing --------------------------------------------------------------------------

void MTableEditorWindow::refreshTitle(const MTableDataAsset* asset)
{
    if (!asset)
    {
        title = "Table Editor";
        return;
    }
    title = SString::format("Table Editor - {0}{1}", FileIO::getFileName(asset->getPath()),
                            SString(asset->isDirty() ? " *" : ""));
}

void MTableEditorWindow::onGui(float /*deltaTime*/)
{
    MTableDataAsset* asset = resolve();
    refreshTitle(asset);   // shows in the tab from the next frame

    if (!asset)
    {
        ImGui::Spacing();
        ImGui::TextDisabled("No table open.");
        ImGui::TextDisabled("Double-click a .csv in the Assets window, or create one with Create > Data > Data Table.");
        return;
    }

    drawToolbar(*asset);
    ImGui::Separator();

    if (asset->getColumnCount() == 0)
        drawEmptyState(*asset);
    else
        drawTable(*asset);

    applyPendingOp(*asset);
}

void MTableEditorWindow::drawToolbar(MTableDataAsset& asset)
{
    ImGui::BeginDisabled(!asset.isDirty());
    if (ImGui::Button("Save"))
        asset.save();
    ImGui::SameLine();
    if (ImGui::Button("Revert"))
    {
        asset.requestReload();
        undoStack.clear();
        redoStack.clear();
        cellEditOpen = false;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Reload the table from its file, dropping unsaved edits.");
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::BeginDisabled(undoStack.empty());
    if (ImGui::Button("Undo"))
        undo(asset);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redoStack.empty());
    if (ImGui::Button("Redo"))
        redo(asset);
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::BeginDisabled(asset.getColumnCount() == 0);
    if (ImGui::Button("+ Row"))
        requestOp(EPendingOp::InsertRow, asset.getRowCount());
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("+ Column"))
        requestOp(EPendingOp::InsertColumn, asset.getColumnCount());

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(120.0f, ImGui::GetContentRegionAvail().x - 170.0f));
    ImGui::InputTextWithHint("##filter", "Filter rows...", &filter);

    ImGui::SameLine();
    ImGui::TextDisabled("%d rows x %d columns", asset.getRowCount(), asset.getColumnCount());
}

void MTableEditorWindow::drawEmptyState(MTableDataAsset& asset)
{
    ImGui::Spacing();
    ImGui::TextDisabled("This table has no columns.");
    if (ImGui::Button("Add a column"))
        requestOp(EPendingOp::InsertColumn, 0);
}

void MTableEditorWindow::buildVisibleRows(const MTableDataAsset& asset)
{
    visibleRows.clear();
    const auto& rows = asset.getRowsRef();
    for (int r = 0; r < static_cast<int>(rows.size()); ++r)
    {
        if (filter.empty())
        {
            visibleRows.push_back(r);
            continue;
        }
        for (const SString& value : rows[r])
        {
            if (containsNoCase(value.str(), filter))
            {
                visibleRows.push_back(r);
                break;
            }
        }
    }
}

void MTableEditorWindow::drawColumnHeader(MTableDataAsset& asset, int column)
{
    const auto& columns = asset.getColumnNamesRef();
    const SString& name = columns[column];
    const bool unnamed   = name.empty();
    const bool duplicate = !unnamed && std::count(columns.begin(), columns.end(), name) > 1;

    ImGui::TableSetColumnIndex(column + 1);
    ImGui::PushID(column);

    std::string label = unnamed ? std::string("(unnamed)") : name.str();
    if (column == 0)
        label += "  (key)";
    if (unnamed || duplicate)
        ImGui::PushStyleColor(ImGuiCol_Text, WARNING_TEXT);
    ImGui::TableHeader(label.c_str());
    if (unnamed || duplicate)
        ImGui::PopStyleColor();

    if (ImGui::IsItemHovered())
    {
        if (unnamed)
            ImGui::SetTooltip("This column has no name: getValue can't find it.");
        else if (duplicate)
            ImGui::SetTooltip("Another column has this name: lookups by name use the first.");
        else if (column == 0)
            ImGui::SetTooltip("Row keys: getValueByKey(key, column) looks rows up by this column.\nRight-click for options.");
        else
            ImGui::SetTooltip("Right-click for options. Double-click to rename.");
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            renameColumn = column;
            renameBuffer = name.str();
            focusRename  = true;
            ImGui::OpenPopup("##column");
        }
    }

    if (ImGui::BeginPopupContextItem("##column"))
    {
        if (renameColumn != column)
        {
            renameColumn = column;
            renameBuffer = name.str();
        }
        ImGui::TextDisabled("Name");
        if (focusRename)
        {
            ImGui::SetKeyboardFocusHere();
            focusRename = false;
        }
        ImGui::SetNextItemWidth(200.0f);
        if (ImGui::InputText("##rename", &renameBuffer, ImGuiInputTextFlags_EnterReturnsTrue))
        {
            requestOp(EPendingOp::RenameColumn, column, 0, renameBuffer);
            ImGui::CloseCurrentPopup();
        }
        else if (ImGui::IsItemDeactivatedAfterEdit())
            requestOp(EPendingOp::RenameColumn, column, 0, renameBuffer);
        ImGui::Separator();
        if (ImGui::MenuItem("Insert Column Left"))
            requestOp(EPendingOp::InsertColumn, column);
        if (ImGui::MenuItem("Insert Column Right"))
            requestOp(EPendingOp::InsertColumn, column + 1);
        ImGui::Separator();
        if (ImGui::MenuItem("Move Left", nullptr, false, column > 0))
            requestOp(EPendingOp::MoveColumn, column, column - 1);
        if (ImGui::MenuItem("Move Right", nullptr, false, column + 1 < asset.getColumnCount()))
            requestOp(EPendingOp::MoveColumn, column, column + 1);
        ImGui::Separator();
        if (ImGui::MenuItem("Delete Column"))
            requestOp(EPendingOp::RemoveColumn, column);
        ImGui::EndPopup();
    }
    else if (renameColumn == column)
        renameColumn = -1;

    ImGui::PopID();
}

void MTableEditorWindow::drawRowHeader(MTableDataAsset& asset, int row)
{
    ImGui::TableSetColumnIndex(0);
    char label[16];
    snprintf(label, sizeof(label), "%d", row);
    ImGui::Selectable(label);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Row %d (getValueAt / getValue row index). Right-click for options.", row);

    if (ImGui::BeginPopupContextItem("##row"))
    {
        if (ImGui::MenuItem("Insert Row Above"))
            requestOp(EPendingOp::InsertRow, row);
        if (ImGui::MenuItem("Insert Row Below"))
            requestOp(EPendingOp::InsertRow, row + 1);
        if (ImGui::MenuItem("Duplicate Row"))
            requestOp(EPendingOp::DuplicateRow, row);
        ImGui::Separator();
        if (ImGui::MenuItem("Move Up", nullptr, false, row > 0))
            requestOp(EPendingOp::MoveRow, row, row - 1);
        if (ImGui::MenuItem("Move Down", nullptr, false, row + 1 < asset.getRowCount()))
            requestOp(EPendingOp::MoveRow, row, row + 1);
        ImGui::Separator();
        if (ImGui::MenuItem("Delete Row"))
            requestOp(EPendingOp::RemoveRow, row);
        ImGui::EndPopup();
    }
}

void MTableEditorWindow::drawTable(MTableDataAsset& asset)
{
    buildVisibleRows(asset);

    const int columnCount = asset.getColumnCount();
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable
                                | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
    // + 1: the row-number column. ImGui tables top out at 512 columns.
    if (columnCount + 1 > 512)
    {
        ImGui::TextColored(WARNING_TEXT, "This table has %d columns; the editor shows up to 511.", columnCount);
        return;
    }
    if (!ImGui::BeginTable("##table", columnCount + 1, flags))
        return;

    // Row numbers and the key column stay in view while scrolling.
    ImGui::TableSetupScrollFreeze(2, 1);
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 36.0f);
    for (int c = 0; c < columnCount; ++c)
    {
        ImGui::PushID(c);
        ImGui::TableSetupColumn("##col", ImGuiTableColumnFlags_WidthFixed, 150.0f);
        ImGui::PopID();
    }

    // Header row
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    ImGui::TableHeader("#");
    for (int c = 0; c < columnCount; ++c)
        drawColumnHeader(asset, c);

    // Repeated keys, for flagging
    std::unordered_map<SString, int> keyCounts;
    for (const auto& row : asset.getRowsRef())
        if (!row[0].empty())
            ++keyCounts[row[0]];

    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 2.0f));

    bool anyCellActive = false;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(visibleRows.size()));
    while (clipper.Step())
    {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
        {
            const int row = visibleRows[i];
            ImGui::TableNextRow();
            ImGui::PushID(row);
            drawRowHeader(asset, row);

            for (int c = 0; c < columnCount; ++c)
            {
                ImGui::TableSetColumnIndex(c + 1);
                const SString& value = asset.getRowsRef()[row][c];

                // Key column: flag empty and repeated keys.
                const char* keyWarning = nullptr;
                if (c == 0)
                {
                    if (value.empty())
                        keyWarning = "No key: getValueByKey can't find this row.";
                    else if (keyCounts[value] > 1)
                        keyWarning = "Another row has this key: lookups by key use the first.";
                    if (keyWarning)
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, WARNING_CELL);
                }

                // Snapshot the table when a cell starts editing; one undo
                // step is recorded when editing ends with a change.
                ImGui::PushID(c);
                std::string text = value.str();
                ImGui::SetNextItemWidth(-FLT_MIN);
                const bool edited = ImGui::InputText("##cell", &text);
                if (keyWarning && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", keyWarning);
                if (ImGui::IsItemActivated())
                {
                    editStart    = capture(asset);
                    cellEditOpen = true;
                }
                if (edited)
                    asset.setValueAt(row, c, SString(text));
                if (ImGui::IsItemActive())
                    anyCellActive = true;
                if (ImGui::IsItemDeactivated() && cellEditOpen)
                {
                    cellEditOpen = false;
                    if (editStart.rows != asset.getRowsRef())
                        pushUndo(std::move(editStart));
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
    }
    clipper.End();

    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Filter hid every row
    if (visibleRows.empty() && asset.getRowCount() > 0)
    {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(1);
        ImGui::TextDisabled("No rows match the filter.");
    }
    ImGui::EndTable();

    // The edited cell scrolled out of the clipper's range: close its step.
    if (cellEditOpen && !anyCellActive && !ImGui::IsAnyItemActive())
    {
        cellEditOpen = false;
        if (editStart.rows != asset.getRowsRef())
            pushUndo(std::move(editStart));
    }
}

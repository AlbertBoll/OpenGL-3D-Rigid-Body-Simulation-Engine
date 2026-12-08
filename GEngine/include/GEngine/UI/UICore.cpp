#include "gepch.h"
#include "../../../src/Assets/TextureBackend.h"
#include "UICore.h"
#include "FramebufferImage.h"
#include "Core/RenderTarget.h"
#include <cmath>
#include <imgui/imgui_internal.h>
#include "Assets/Textures/Texture.h"

namespace GEngine
{

	namespace UI
	{

        namespace
        {
            FramebufferResult DrawFramebufferImage(float width,float height,auto acquire)
            {
                if (!std::isfinite(width) || !std::isfinite(height) || width<=0 || height<=0)
                    return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription,"UI image dimensions must be positive and finite"});
                auto attachment=acquire();
                if(!attachment)return std::unexpected(attachment.error());
                auto name=Asset::AssetDetail::TextureBackend::Name(Asset::TextureView(std::move(*attachment)));
                if(!name)return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidView,"UI framebuffer attachment is no longer live"});
                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<std::uintptr_t>(*name)),{width,height},{0,1},{1,0});
                return {};
            }
        }

        FramebufferResult FramebufferImage(const RenderTarget& target,float width,float height)
        {
            return DrawFramebufferImage(width,height,[&]{return target.DisplayColorView();});
        }

        FramebufferResult FramebufferImage(const Asset::AttachmentView& color,float width,float height)
        {
            return DrawFramebufferImage(width,height,[&]() -> std::expected<Asset::AttachmentView,FramebufferError>{return color;});
        }

		static int s_UIContextID = 0;
		static uint32_t s_Counter = 0;
		static char s_IDBuffer[16] = "##";
		static char s_LabelIDBuffer[1024];

		const char* GEngine::UI::GenerateID()
		{

			_itoa_s(s_Counter++, s_IDBuffer + 2, sizeof(s_IDBuffer) - 2, 16);
			return s_IDBuffer;

		}

		const char* GenerateLabelID(std::string_view label)
		{
			*fmt::format_to_n(s_LabelIDBuffer, std::size(s_LabelIDBuffer), "{}##{}", label, s_Counter++).out = 0;
			return s_LabelIDBuffer;
		}

		void PushID()
		{
			ImGui::PushID(s_UIContextID++);
			s_Counter = 0;
		}

		void PopID()
		{
			ImGui::PopID();
			s_UIContextID--;
		}

		bool IsInputEnabled()
		{
			const auto& io = ImGui::GetIO();
			return (io.ConfigFlags & ImGuiConfigFlags_NoMouse) == 0 && (io.ConfigFlags & ImGuiConfigFlags_NavNoCaptureKeyboard) == 0;
		}

		void SetInputEnabled(bool enabled)
		{
			auto& io = ImGui::GetIO();

			if (enabled)
			{
				io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
				io.ConfigFlags &= ~ImGuiConfigFlags_NavNoCaptureKeyboard;
			}
			else
			{
				io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
				io.ConfigFlags |= ImGuiConfigFlags_NavNoCaptureKeyboard;
			}
		}

		void ShiftCursorX(float distance)
		{
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + distance);
		}

		void ShiftCursorY(float distance)
		{
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + distance);
		}

		void ShiftCursor(float x, float y)
		{
			const ImVec2 cursor = ImGui::GetCursorPos();
			ImGui::SetCursorPos(ImVec2(cursor.x + x, cursor.y + y));
		}

		void BeginPropertyGrid(uint32_t columns)
		{
			PushID();
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 8.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));
			ImGui::Columns(columns);
		}

		bool BeginTreeNode(const char* name, bool defaultOpen)
		{
			ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
			if (defaultOpen)
				treeNodeFlags |= ImGuiTreeNodeFlags_DefaultOpen;

			return ImGui::TreeNodeEx(name, treeNodeFlags);
		}

		void EndTreeNode()
		{
			ImGui::TreePop();
		}

		//void EndPropertyGrid()
		//{
		//	ImGui::Columns(1);
		//	Draw::Underline();
		//	ImGui::PopStyleVar(2); // ItemSpacing, FramePadding
		//	ShiftCursorY(18.0f);
		//	PopID();
		//}

		bool TableRowClickable(const char* id, float rowHeight)
		{
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			window->DC.CurrLineSize.y = rowHeight;

			ImGui::TableNextRow(0, rowHeight);
			ImGui::TableNextColumn();

			window->DC.CurrLineTextBaseOffset = 3.0f;
			const ImVec2 rowAreaMin = ImGui::TableGetCellBgRect(ImGui::GetCurrentTable(), 0).Min;
			const ImVec2 rowAreaMax = { ImGui::TableGetCellBgRect(ImGui::GetCurrentTable(), ImGui::TableGetColumnCount() - 1).Max.x, rowAreaMin.y + rowHeight };

			ImGui::PushClipRect(rowAreaMin, rowAreaMax, false);

			bool isRowHovered, held;
			bool isRowClicked = ImGui::ButtonBehavior(ImRect(rowAreaMin, rowAreaMax), ImGui::GetID(id),
				&isRowHovered, &held, ImGuiButtonFlags_AllowItemOverlap);

			ImGui::SetItemAllowOverlap();
			ImGui::PopClipRect();

			return isRowClicked;
		}

		void Separator(ImVec2 size, ImVec4 color)
		{
			ImGui::PushStyleColor(ImGuiCol_ChildBg, color);
			ImGui::BeginChild("sep", size);
			ImGui::EndChild();
			ImGui::PopStyleColor();
		}

		bool IsWindowFocused(const char* windowName, const bool checkRootWindow)
		{
			ImGuiWindow* currentNavWindow = GImGui->NavWindow;

			if (checkRootWindow)
			{
				// Get the actual nav window (not e.g a table)
				ImGuiWindow* lastWindow = NULL;
				while (lastWindow != currentNavWindow)
				{
					lastWindow = currentNavWindow;
					currentNavWindow = currentNavWindow->RootWindow;
				}
			}
			return currentNavWindow == ImGui::FindWindowByName(windowName);
		}

		void HelpMarker(const char* desc)
		{
			ImGui::TextDisabled("(?)");
			if (ImGui::IsItemHovered())
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
				ImGui::TextUnformatted(desc);
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
		}

        static ImTextureID GetTextureID(const Asset::Texture* texture)
        {
            auto name = Asset::AssetDetail::TextureBackend::Name(texture->View());
            if (!name) { GENGINE_CORE_ERROR("UI texture: {}", name.error().message); return nullptr; }
            return reinterpret_cast<ImTextureID>(static_cast<std::uintptr_t>(*name));
        }

		void Image(const Asset::Texture* image, const ImVec2& size, const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint_col, const ImVec4& border_col)
		{
			if (const auto id = GetTextureID(image)) ImGui::Image(id, size, uv0, uv1, tint_col, border_col);
		}

        void DrawImage(const Asset::Texture* image, const ImVec2& minimum, const ImVec2& maximum,
                       const ImVec2& uv0, const ImVec2& uv1, const ImVec4& tint)
        {
            if(image) if(const auto id=GetTextureID(image))
                ImGui::GetWindowDrawList()->AddImage(id,minimum,maximum,uv0,uv1,ImGui::GetColorU32(tint));
        }

		bool ImageButton(const Asset::Texture* image, const ImVec2& size, const ImVec4& tint)
		{
			const auto id = GetTextureID(image);
            return id && ImGui::ImageButton(id, size, ImVec2(0, 0), ImVec2(1, 1), -1, ImVec4(0, 0, 0, 0), tint);
		}

	}
}

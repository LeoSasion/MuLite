// Include the private widget implementation to exercise its two native allocators
// without linking the display, font and input code behind the virtual table.
#include "ui/chat/ChatListBox.cpp"
#include <cassert>

int main()
{
    for (int cycle = 0; cycle < 2000; ++cycle) {
        auto* widget = reinterpret_cast<DWORD*>(ChatWidget_Allocate(0x5C8));
        assert(widget);
        auto& pointers = ChatWidget_Pointers(widget);
        auto* head = pointers.list1 = ChatLB_NewListHead(12);
        assert(head);
        for (DWORD id = 1; id <= 32; ++id) {
            auto* node = ChatLBNode_InsertFront(head, 12);
            assert(node);
            DWORD payload[3] = {id, id + 1, id + 2};
            memcpy(ChatLBNode_Data(node), payload, sizeof(payload));
            ++widget[3];
        }
        for (DWORD id = 32; id; --id) {
            ChatListBox_DequeueFront(widget);
            assert(widget[3] == id - 1);
            assert(widget[4] == id && widget[5] == id + 1 && widget[6] == id + 2);
        }
        assert(head->next == head && head->prev == head);
        ChatListBox_DequeueFront(widget);
        assert(widget[3] == 0);
        ChatLB_dtor(widget, 0, 1);
    }
    puts("PASS 2000 chat widgets, 64000 dequeues, links and payload");
}

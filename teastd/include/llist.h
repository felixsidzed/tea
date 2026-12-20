
#pragma once

#include <cstddef>
#include <cstdint>

#define containerof(node, member) ((decltype(node))((uint8_t*)(node) - offsetof(decltype(*(node)), member)))

template<typename T>
struct ListNode {
	ListNode* next = nullptr;
	ListNode* prev = nullptr;
};

template<typename T>
struct List {
	using Node = ListNode<T>;

	Node* head = nullptr;
	Node* tail = nullptr;

	bool empty() const {
		return !head;
	}

	void pushback(Node* n) {
		n->next = nullptr;
		n->prev = tail;

		if (tail) tail->next = n;
		else head = n;

		tail = n;
	}

	void pushfront(Node* n) {
		n->prev = nullptr;
		n->next = head;

		if (head) head->prev = n;
		else tail = n;

		head = n;
	}

	void remove(Node* n) {
		if (n->prev) n->prev->next = n->next;
		else head = n->next;

		if (n->next) n->next->prev = n->prev;
		else tail = n->prev;

		n->next = n->prev = nullptr;
	}

	Node* popfront() {
		Node* n = head;
		if (n) remove(n);
		return n;
	}
};

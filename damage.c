#include "damage.h"

void damage_cells(struct damage* d, int first, int end, int left, int right)
{
	if (first < 0) first = 0;
	if (end > DAMAGE_MAX_ROWS) end = DAMAGE_MAX_ROWS;
	if (left < 0) left = 0;
	if (right > DAMAGE_MAX_COLS) right = DAMAGE_MAX_COLS;
	if (left >= right) return;

	for (int r = first; r < end; r++)
	{
		if (d->right[r] == 0 || left < d->left[r]) d->left[r] = (unsigned char)left;
		if (right > d->right[r]) d->right[r] = (unsigned char)right;
	}
}

// row `to` takes the marks of row `from`; a row slid in from outside is all new
static void move_row(struct damage* d, int to, int from, int top, int bottom)
{
	int inside = from >= top && from < bottom;
	d->left[to] = inside ? d->left[from] : 0;
	d->right[to] = inside ? d->right[from] : DAMAGE_MAX_COLS;
}

int damage_scroll(struct damage* d, int top, int bottom, int by)
{
	if (top < 0 || bottom > DAMAGE_MAX_ROWS) return 0;
	if (d->offset != 0 && (d->top != top || d->bottom != bottom)) return 0;

	// cells still waiting to be repainted move with their text
	if (by > 0)
	{
		for (int r = top; r < bottom; r++) move_row(d, r, r + by, top, bottom);
	}
	else
	{
		for (int r = bottom - 1; r >= top; r--) move_row(d, r, r + by, top, bottom);
	}

	d->top = top;
	d->bottom = bottom;
	d->offset += by;
	return 1;
}

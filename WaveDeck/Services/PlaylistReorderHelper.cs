namespace WaveDeck.Services;

public readonly record struct ReorderResult(bool Changed, int NewStartIndex, int MovedCount);

public static class PlaylistReorderHelper
{
    public static ReorderResult MoveItemsToIndex<T>(IList<T> list, IEnumerable<T> selectedItems, int insertBeforeIndex)
        where T : class
    {
        if (list.Count == 0)
            return new ReorderResult(false, 0, 0);

        var selectedSet = new HashSet<T>(selectedItems, ReferenceEqualityComparer.Instance);
        if (selectedSet.Count == 0)
            return new ReorderResult(false, 0, 0);

        var orderedIndices = new List<int>(selectedSet.Count);
        var orderedItems = new List<T>(selectedSet.Count);
        for (int i = 0; i < list.Count; i++)
        {
            var item = list[i];
            if (selectedSet.Contains(item))
            {
                orderedIndices.Add(i);
                orderedItems.Add(item);
            }
        }

        if (orderedItems.Count == 0)
            return new ReorderResult(false, 0, 0);

        int clampedInsert = Math.Clamp(insertBeforeIndex, 0, list.Count);
        int removedBefore = 0;
        foreach (int idx in orderedIndices)
        {
            if (idx < clampedInsert)
                removedBefore++;
        }

        int destIndex = clampedInsert - removedBefore;

        bool alreadyInPlace = true;
        for (int i = 0; i < orderedIndices.Count; i++)
        {
            if (orderedIndices[i] != destIndex + i)
            {
                alreadyInPlace = false;
                break;
            }
        }

        if (alreadyInPlace)
            return new ReorderResult(false, destIndex, orderedItems.Count);

        for (int i = orderedIndices.Count - 1; i >= 0; i--)
            list.RemoveAt(orderedIndices[i]);

        for (int i = 0; i < orderedItems.Count; i++)
            list.Insert(destIndex + i, orderedItems[i]);

        return new ReorderResult(true, destIndex, orderedItems.Count);
    }

    public static ReorderResult MoveItemsByOffset<T>(IList<T> list, IEnumerable<T> selectedItems, int delta)
        where T : class
    {
        if (list.Count == 0 || delta == 0)
            return new ReorderResult(false, 0, 0);

        var selectedSet = new HashSet<T>(selectedItems, ReferenceEqualityComparer.Instance);
        if (selectedSet.Count == 0)
            return new ReorderResult(false, 0, 0);

        var orderedIndices = new List<int>(selectedSet.Count);
        for (int i = 0; i < list.Count; i++)
        {
            if (selectedSet.Contains(list[i]))
                orderedIndices.Add(i);
        }

        if (orderedIndices.Count == 0)
            return new ReorderResult(false, 0, 0);

        bool changed = false;
        if (delta < 0)
        {
            for (int i = 0; i < orderedIndices.Count; i++)
            {
                int idx = orderedIndices[i];
                int target = idx - 1;
                if (target < 0)
                    continue;
                if (i > 0 && orderedIndices[i - 1] == target)
                    continue;

                (list[target], list[idx]) = (list[idx], list[target]);
                orderedIndices[i] = target;
                changed = true;
            }
        }
        else
        {
            for (int i = orderedIndices.Count - 1; i >= 0; i--)
            {
                int idx = orderedIndices[i];
                int target = idx + 1;
                if (target >= list.Count)
                    continue;
                if (i < orderedIndices.Count - 1 && orderedIndices[i + 1] == target)
                    continue;

                (list[target], list[idx]) = (list[idx], list[target]);
                orderedIndices[i] = target;
                changed = true;
            }
        }

        return new ReorderResult(changed, orderedIndices[0], orderedIndices.Count);
    }

    public static ReorderResult MoveItemsToTop<T>(IList<T> list, IEnumerable<T> selectedItems)
        where T : class
        => MoveItemsToIndex(list, selectedItems, 0);

    public static ReorderResult MoveItemsToBottom<T>(IList<T> list, IEnumerable<T> selectedItems)
        where T : class
        => MoveItemsToIndex(list, selectedItems, list.Count);

    public static ReorderResult MoveItemsAfterReference<T>(IList<T> list, IEnumerable<T> selectedItems, T? referenceItem)
        where T : class
    {
        var itemsToMove = selectedItems
            .Where(item => referenceItem == null || !ReferenceEquals(item, referenceItem))
            .ToList();

        if (itemsToMove.Count == 0)
            return new ReorderResult(false, 0, 0);

        int insertBefore = 0;
        if (referenceItem != null)
        {
            int refIdx = list.IndexOf(referenceItem);
            if (refIdx >= 0)
                insertBefore = refIdx + 1;
        }

        return MoveItemsToIndex(list, itemsToMove, insertBefore);
    }
}

package javax.microedition.m3g;

import java.util.Vector;

final class ProbeList<T> {
    private final Vector entries;
    ProbeList() { entries = new Vector(); }
    ProbeList(int capacity) { entries = new Vector(capacity); }
    void add(T value) { entries.addElement(value); }
    void addElement(T value) { add(value); }
    T get(int index) { return (T) entries.elementAt(index); }
    T elementAt(int index) { return get(index); }
    void set(int index, T value) { entries.setElementAt(value, index); }
    int size() { return entries.size(); }
    boolean isEmpty() { return entries.isEmpty(); }
    void clear() { entries.removeAllElements(); }
    boolean contains(T value) { return entries.contains(value); }
    boolean removeElement(T value) { return entries.removeElement(value); }
    void remove(int index) { entries.removeElementAt(index); }
    void remove(T value) { entries.removeElement(value); }
    void add(int index, T value) { entries.insertElementAt(value, index); }
}

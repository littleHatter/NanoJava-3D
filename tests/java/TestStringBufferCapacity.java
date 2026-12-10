public class TestStringBufferCapacity {
    public static void main(String[] args) {
        StringBuffer buffer = new StringBuffer(16);
        buffer.append("track");
        String before = buffer.toString();
        for (int i = 0; i < 100; i++) {
            String current = buffer.toString();
            buffer.delete(0, buffer.length());
            buffer.append("track");
            if (buffer.capacity() != 16 || !current.equals("track"))
                throw new RuntimeException("Copy-on-write changed capacity or snapshot");
        }
        buffer.setCharAt(0, 'T');
        if (!before.equals("track") || !buffer.toString().equals("Track"))
            throw new RuntimeException("Shared string changed");
        buffer.ensureCapacity(40);
        if (buffer.capacity() < 40 || !buffer.toString().equals("Track"))
            throw new RuntimeException("Required growth failed");
        System.out.println("StringBuffer capacity OK");
    }
}
